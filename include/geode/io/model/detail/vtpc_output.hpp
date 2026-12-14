/*
 * Copyright (c) 2019 - 2026 Geode-solutions
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 *
 */

#pragma once

#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <pugixml.hpp>

#include <absl/algorithm/container.h>
#include <absl/container/flat_hash_map.h>
#include <absl/strings/ascii.h>
#include <absl/strings/escaping.h>
#include <absl/strings/str_cat.h>

#include <geode/basic/uuid.hpp>

#include <geode/model/mixin/core/block_collection.hpp>
#include <geode/model/mixin/core/corner_collection.hpp>
#include <geode/model/mixin/core/line_collection.hpp>
#include <geode/model/mixin/core/model_boundary.hpp>
#include <geode/model/mixin/core/surface_collection.hpp>

#include <geode/io/model/detail/vtm_output.hpp>

namespace geode
{
    namespace detail
    {
        /*!
         * Same rules as vtkDataAssembly::MakeValidNodeName: only
         * [A-Za-z0-9_.-] characters are kept, the name starts with a letter
         * or '_' and "dataset" is reserved
         */
        inline std::string vtk_assembly_node_name( std::string_view name )
        {
            std::string result;
            for( const auto character : name )
            {
                if( absl::ascii_isalnum(
                        static_cast< unsigned char >( character ) )
                    || character == '_' || character == '.'
                    || character == '-' )
                {
                    result.push_back( character );
                }
            }
            if( result.empty()
                || !( absl::ascii_isalpha(
                          static_cast< unsigned char >( result.front() ) )
                      || result.front() == '_' ) )
            {
                result.insert( 0, "_" );
            }
            if( result == "dataset" )
            {
                result.insert( 0, "_" );
            }
            return result;
        }

        /*!
         * Writes a model as a vtkPartitionedDataSetCollection: one partition
         * per component and a vtkDataAssembly describing the model
         * components and collections. Surfaces are written from dimension 2
         * and blocks in dimension 3 only.
         * Derived classes override write_assembly_groups to add their own
         * collection groups.
         */
        template < typename Model, index_t dimension >
        class VTPCOutputImpl : public VTKModelOutputImpl< Model, dimension >
        {
            static constexpr auto DATASET_NODE = "dataset";

        public:
            VTPCOutputImpl( std::string_view filename, const Model& model )
                : VTKModelOutputImpl< Model, dimension >{ filename, model,
                      "vtkPartitionedDataSetCollection" }
            {
            }

        protected:
            /*!
             * Appends an assembly node to parent, named after name made valid
             * for VTK and unique among its siblings. Its id is set when the
             * assembly is written.
             */
            pugi::xml_node add_assembly_group(
                pugi::xml_node parent, std::string_view name )
            {
                auto node_name = vtk_assembly_node_name( name );
                if( parent.child( node_name.c_str() ) )
                {
                    index_t counter{ 0 };
                    for( const auto& child : parent.children() )
                    {
                        if( std::string_view{ child.name() } != DATASET_NODE )
                        {
                            counter++;
                        }
                    }
                    while( parent.child(
                        absl::StrCat( node_name, "_", counter ).c_str() ) )
                    {
                        counter++;
                    }
                    node_name = absl::StrCat( node_name, "_", counter );
                }
                return parent.append_child( node_name.c_str() );
            }

            /*!
             * Appends one dataset node per component, referencing its
             * partition
             */
            template < typename ComponentRange >
            void add_assembly_datasets(
                pugi::xml_node node, ComponentRange&& components )
            {
                std::vector< index_t > indices;
                for( const auto& component : components )
                {
                    indices.push_back( dataset_index( component.id() ) );
                }
                absl::c_sort( indices );
                for( const auto index : indices )
                {
                    node.append_child( DATASET_NODE )
                        .append_attribute( "id" )
                        .set_value( index );
                }
            }

            /*!
             * Appends a group named group_name with one node per collection,
             * sorted by uuid, holding the datasets of items( collection )
             */
            template < typename CollectionRange, typename ItemsGetter >
            void add_assembly_collections( pugi::xml_node parent,
                std::string_view group_name,
                CollectionRange&& collections,
                ItemsGetter&& items )
            {
                auto group = add_assembly_group( parent, group_name );
                for( const auto* collection : sorted_components(
                         std::forward< CollectionRange >( collections ) ) )
                {
                    auto node = add_assembly_group(
                        group, collection->name().value_or(
                                   collection->id().string() ) );
                    add_assembly_datasets( node, items( *collection ) );
                }
            }

            /*!
             * Index of the partition holding the component mesh
             */
            index_t dataset_index( const uuid& component_id ) const
            {
                const auto index = dataset_indices_.find( component_id );
                OpenGeodeIOModelException::check_exception(
                    index != dataset_indices_.end(), nullptr,
                    OpenGeodeException::TYPE::internal,
                    "[VTPCOutput] No partition for component ",
                    component_id.string() );
                return index->second;
            }

            /*!
             * Writes all the assembly groups (Components and collections)
             * below the assembly root. Overriders call this base
             * implementation first, then add their own groups.
             */
            virtual void write_assembly_groups( pugi::xml_node assembly_root )
            {
                const auto& model = this->mesh();
                auto components =
                    add_assembly_group( assembly_root, "Components" );
                add_assembly_datasets(
                    add_assembly_group( components, "Corners" ),
                    model.corners() );
                add_assembly_datasets(
                    add_assembly_group( components, "Lines" ), model.lines() );
                if constexpr( dimension >= 2 )
                {
                    add_assembly_datasets(
                        add_assembly_group( components, "Surfaces" ),
                        model.surfaces() );
                }
                if constexpr( dimension == 3 )
                {
                    add_assembly_datasets(
                        add_assembly_group( components, "Blocks" ),
                        model.blocks() );
                }
                add_assembly_collections( assembly_root, "ModelBoundaries",
                    model.model_boundaries(), [&model]( const auto& boundary ) {
                        return model.model_boundary_items( boundary );
                    } );
                add_assembly_collections( assembly_root, "CornerCollections",
                    model.corner_collections(),
                    [&model]( const auto& collection ) {
                        return model.corner_collection_items( collection );
                    } );
                add_assembly_collections( assembly_root, "LineCollections",
                    model.line_collections(),
                    [&model]( const auto& collection ) {
                        return model.line_collection_items( collection );
                    } );
                if constexpr( dimension >= 2 )
                {
                    add_assembly_collections( assembly_root,
                        "SurfaceCollections", model.surface_collections(),
                        [&model]( const auto& collection ) {
                            return model.surface_collection_items( collection );
                        } );
                }
                if constexpr( dimension == 3 )
                {
                    add_assembly_collections( assembly_root, "BlockCollections",
                        model.block_collections(),
                        [&model]( const auto& collection ) {
                            return model.block_collection_items( collection );
                        } );
                }
            }

        private:
            void write_piece( pugi::xml_node& object ) final
            {
                write_partitions( object );
                write_assembly( object );
            }

            void write_partitions( pugi::xml_node& object )
            {
                index_t partition{ 0 };
                const auto write_partition =
                    [&object, &partition, this]( const auto& component,
                        index_t /*unused*/, const std::string& name,
                        const std::string& file ) {
                        auto partitions = object.append_child( "Partitions" );
                        partitions.append_attribute( "index" ).set_value(
                            partition );
                        partitions.append_attribute( "name" ).set_value(
                            name.c_str() );
                        auto dataset = partitions.append_child( "DataSet" );
                        dataset.append_attribute( "index" ).set_value( 0 );
                        dataset.append_attribute( "file" ).set_value(
                            file.c_str() );
                        dataset_indices_.emplace( component.id(), partition++ );
                    };
                this->write_components(
                    this->mesh().corners(), write_partition );
                this->write_components( this->mesh().lines(), write_partition );
                if constexpr( dimension >= 2 )
                {
                    this->write_components(
                        this->mesh().surfaces(), write_partition );
                }
                if constexpr( dimension == 3 )
                {
                    this->write_components(
                        this->mesh().blocks(), write_partition );
                }
            }

            void write_assembly( pugi::xml_node& object )
            {
                pugi::xml_document assembly;
                auto root = assembly.append_child( "assembly" );
                root.append_attribute( "type" ).set_value( "vtkDataAssembly" );
                root.append_attribute( "version" ).set_value( "1.0" );
                root.append_attribute( "id" ).set_value( 0 );
                write_assembly_groups( root );
                number_assembly_nodes( root );
                std::ostringstream content;
                assembly.save( content, "",
                    pugi::format_raw | pugi::format_no_declaration );
                auto data_assembly = object.append_child( "DataAssembly" );
                data_assembly.append_attribute( "encoding" )
                    .set_value( "base64" );
                data_assembly.text().set(
                    absl::Base64Escape( content.str() ).c_str() );
            }

            // Sets the id of every node below the root, except datasets, in
            // document order from 1, whatever the order in which the groups
            // were added and whether they were added by add_assembly_group
            static void number_assembly_nodes( pugi::xml_node& root )
            {
                class Numbering : public pugi::xml_tree_walker
                {
                public:
                    bool for_each( pugi::xml_node& node ) final
                    {
                        if( node.type() == pugi::node_element
                            && std::string_view{ node.name() } != DATASET_NODE )
                        {
                            auto id = node.attribute( "id" );
                            if( !id )
                            {
                                id = node.append_attribute( "id" );
                            }
                            id.set_value( next_id_++ );
                        }
                        return true;
                    }

                private:
                    index_t next_id_{ 1 };
                };
                Numbering numbering;
                root.traverse( numbering );
            }

            absl::flat_hash_map< uuid, index_t > dataset_indices_;
        };
    } // namespace detail
} // namespace geode
