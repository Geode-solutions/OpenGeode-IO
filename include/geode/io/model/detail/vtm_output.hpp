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

#include <filesystem>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <async++.h>

#include <absl/algorithm/container.h>
#include <absl/container/fixed_array.h>
#include <absl/container/flat_hash_set.h>
#include <absl/strings/ascii.h>
#include <absl/strings/match.h>
#include <absl/strings/str_cat.h>

#include <geode/basic/detail/geode_output_impl.hpp>
#include <geode/basic/filename.hpp>
#include <geode/basic/range.hpp>
#include <geode/basic/uuid.hpp>

#include <geode/mesh/core/edged_curve.hpp>
#include <geode/mesh/core/hybrid_solid.hpp>
#include <geode/mesh/core/point_set.hpp>
#include <geode/mesh/core/polygonal_surface.hpp>
#include <geode/mesh/core/polyhedral_solid.hpp>
#include <geode/mesh/core/regular_grid_solid.hpp>
#include <geode/mesh/core/regular_grid_surface.hpp>
#include <geode/mesh/core/tetrahedral_solid.hpp>
#include <geode/mesh/core/triangulated_surface.hpp>
#include <geode/mesh/io/edged_curve_output.hpp>
#include <geode/mesh/io/hybrid_solid_output.hpp>
#include <geode/mesh/io/point_set_output.hpp>
#include <geode/mesh/io/polygonal_surface_output.hpp>
#include <geode/mesh/io/polyhedral_solid_output.hpp>
#include <geode/mesh/io/regular_grid_output.hpp>
#include <geode/mesh/io/tetrahedral_solid_output.hpp>
#include <geode/mesh/io/triangulated_surface_output.hpp>

#include <geode/model/mixin/core/block.hpp>
#include <geode/model/mixin/core/corner.hpp>
#include <geode/model/mixin/core/line.hpp>
#include <geode/model/mixin/core/surface.hpp>

#include <geode/io/image/detail/vtk_output.hpp>
#include <geode/io/model/common.hpp>

namespace geode
{
    namespace detail
    {
        /*!
         * Writes a component mesh with its output factory: the save_*
         * functions would log one message per component.
         */
        template < typename Factory, typename Mesh >
        void write_component_mesh( const Mesh& mesh, std::string_view filename )
        {
            geode_object_output_writer< Factory >( filename )->write( mesh );
        }

        /*!
         * File name of a component mesh, relative to the files directory
         */
        template < index_t dimension >
        std::string component_mesh_file( const Corner< dimension >& corner )
        {
            return absl::StrCat( "Corner_", corner.id().string(), ".vtp" );
        }

        template < index_t dimension >
        std::string component_mesh_file( const Line< dimension >& line )
        {
            return absl::StrCat( "Line_", line.id().string(), ".vtp" );
        }

        template < index_t dimension >
        std::string component_mesh_file( const Surface< dimension >& surface )
        {
            // Regular grids are written as VTK image data
            const auto* extension =
                dynamic_cast< const RegularGrid2D* >( &surface.mesh() )
                    ? ".vti"
                    : ".vtp";
            return absl::StrCat( "Surface_", surface.id().string(), extension );
        }

        inline std::string component_mesh_file( const Block3D& block )
        {
            // Regular grids are written as VTK image data
            const auto* extension =
                dynamic_cast< const RegularGrid3D* >( &block.mesh() ) ? ".vti"
                                                                      : ".vtu";
            return absl::StrCat( "Block_", block.id().string(), extension );
        }

        template < index_t dimension >
        void write_component_mesh_file(
            const Corner< dimension >& corner, std::string_view file )
        {
            write_component_mesh< PointSetOutputFactory< dimension > >(
                corner.mesh(), file );
        }

        template < index_t dimension >
        void write_component_mesh_file(
            const Line< dimension >& line, std::string_view file )
        {
            write_component_mesh< EdgedCurveOutputFactory< dimension > >(
                line.mesh(), file );
        }

        template < index_t dimension >
        void write_component_mesh_file(
            const Surface< dimension >& surface, std::string_view file )
        {
            const auto& mesh = surface.mesh();
            if( const auto* triangulated =
                    dynamic_cast< const TriangulatedSurface< dimension >* >(
                        &mesh ) )
            {
                write_component_mesh<
                    TriangulatedSurfaceOutputFactory< dimension > >(
                    *triangulated, file );
            }
            else if( const auto* polygonal =
                         dynamic_cast< const PolygonalSurface< dimension >* >(
                             &mesh ) )
            {
                write_component_mesh<
                    PolygonalSurfaceOutputFactory< dimension > >(
                    *polygonal, file );
            }
            else if( const auto* grid =
                         dynamic_cast< const RegularGrid2D* >( &mesh ) )
            {
                write_component_mesh< RegularGridOutputFactory2D >(
                    *grid, file );
            }
            else
            {
                throw OpenGeodeIOModelException{ nullptr,
                    OpenGeodeException::TYPE::internal,
                    "[Surfaces::save_surfaces] Cannot find the "
                    "explicit SurfaceMesh type" };
            }
        }

        inline void write_component_mesh_file(
            const Block3D& block, std::string_view file )
        {
            const auto& mesh = block.mesh();
            if( const auto* tetra =
                    dynamic_cast< const TetrahedralSolid3D* >( &mesh ) )
            {
                write_component_mesh< TetrahedralSolidOutputFactory3D >(
                    *tetra, file );
            }
            else if( const auto* hybrid =
                         dynamic_cast< const HybridSolid3D* >( &mesh ) )
            {
                write_component_mesh< HybridSolidOutputFactory3D >(
                    *hybrid, file );
            }
            else if( const auto* poly =
                         dynamic_cast< const PolyhedralSolid3D* >( &mesh ) )
            {
                write_component_mesh< PolyhedralSolidOutputFactory3D >(
                    *poly, file );
            }
            else if( const auto* grid =
                         dynamic_cast< const RegularGrid3D* >( &mesh ) )
            {
                write_component_mesh< RegularGridOutputFactory3D >(
                    *grid, file );
            }
            else
            {
                throw OpenGeodeIOModelException{ nullptr,
                    OpenGeodeException::TYPE::internal,
                    "[Blocks::save_blocks] Cannot find the explicit "
                    "SolidMesh type." };
            }
        }

        /*!
         * Components of a range sorted by uuid, the order used in the VTK
         * multiblock files
         */
        template < typename ComponentRange >
        auto sorted_components( ComponentRange&& range )
        {
            using Component = std::remove_cv_t<
                std::remove_reference_t< decltype( *range.begin() ) > >;
            std::vector< const Component* > components;
            for( const auto& component : range )
            {
                components.push_back( &component );
            }
            absl::c_sort(
                components, []( const Component* lhs, const Component* rhs ) {
                    return lhs->id() < rhs->id();
                } );
            return components;
        }

        /*!
         * Shared core of the VTK multiblock model outputs (.vtm, .vtpc): one
         * mesh file per component, written in a directory named after the
         * output file.
         */
        template < typename Model, index_t dimension >
        class VTKModelOutputImpl : public VTKOutputImpl< Model >
        {
        public:
            std::vector< std::string > files()
            {
                return std::move( files_ );
            }

        protected:
            VTKModelOutputImpl( std::string_view filename,
                const Model& model,
                const char* type )
                : VTKOutputImpl< Model >{ filename, model, type },
                  files_directory_{
                      filepath_without_extension( filename ).string()
                  },
                  prefix_{ filename_without_extension( filename ).string() }
            {
                if( std::filesystem::path{ to_string( filename ) }
                        .is_relative() )
                {
                    std::filesystem::create_directory(
                        std::filesystem::current_path() / files_directory_ );
                }
                else
                {
                    std::filesystem::create_directory( files_directory_ );
                }
                remove_previous_pieces();
                add_file( to_string( filename ) );
            }

            std::string_view prefix() const
            {
                return prefix_;
            }

            std::string_view files_directory() const
            {
                return files_directory_;
            }

            void add_file( const std::string& filename )
            {
                files_.emplace_back( filename );
            }

            /*!
             * Writes the mesh of each component, sorted by uuid, and calls
             * write_dataset( component, index, name, file ) for each of them,
             * with its index in the range, its unique name and its file path
             * relative to the output file
             */
            template < typename ComponentRange, typename DatasetWriter >
            void write_components(
                ComponentRange&& range, DatasetWriter&& write_dataset )
            {
                const auto components = sorted_components(
                    std::forward< ComponentRange >( range ) );
                absl::FixedArray< async::task< void > > tasks(
                    components.size() );
                absl::flat_hash_set< std::string > names;
                for( const auto counter : Range{ components.size() } )
                {
                    const auto& component = *components[counter];
                    auto name =
                        component.name().value_or( component.id().string() );
                    if( !names.emplace( name ).second )
                    {
                        name = absl::StrCat( name, "_", counter );
                    }
                    const auto mesh_file = component_mesh_file( component );
                    write_dataset( component, counter, name,
                        absl::StrCat( prefix_, "/", mesh_file ) );
                    auto file =
                        absl::StrCat( files_directory_, "/", mesh_file );
                    add_file( file );
                    tasks[counter] =
                        async::spawn( [&component, file = std::move( file )] {
                            write_component_mesh_file( component, file );
                        } );
                }
                auto all_tasks = async::when_all( tasks.begin(), tasks.end() );
                all_tasks.wait();
                for( auto& task : all_tasks.get() )
                {
                    task.get();
                }
            }

        private:
            /*!
             * Removes the pieces written by a previous export to the same
             * path: the new file would not reference them. Other files
             * of the directory are kept.
             */
            void remove_previous_pieces() const
            {
                std::error_code error;
                for( const auto& entry : std::filesystem::directory_iterator{
                         files_directory_, error } )
                {
                    if( entry.is_regular_file( error )
                        && is_piece( entry.path() ) )
                    {
                        std::filesystem::remove( entry.path(), error );
                    }
                }
            }

            static bool is_piece( const std::filesystem::path& path )
            {
                const auto extension = path.extension().string();
                if( extension != ".vtp" && extension != ".vtu"
                    && extension != ".vti" )
                {
                    return false;
                }
                const auto stem = path.stem().string();
                for( const std::string_view component :
                    { "Corner_", "Line_", "Surface_", "Block_" } )
                {
                    if( absl::StartsWith( stem, component ) )
                    {
                        return is_uuid( std::string_view{ stem }.substr(
                            component.size() ) );
                    }
                }
                return false;
            }

            static bool is_uuid( std::string_view string )
            {
                constexpr std::string_view PATTERN{
                    "xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx"
                };
                if( string.size() != PATTERN.size() )
                {
                    return false;
                }
                for( const auto index : Range{ PATTERN.size() } )
                {
                    const auto character = string[index];
                    if( PATTERN[index] == '-'
                            ? character != '-'
                            : !absl::ascii_isxdigit( character ) )
                    {
                        return false;
                    }
                }
                return true;
            }

            std::string files_directory_;
            std::vector< std::string > files_;
            std::string prefix_;
        };

        template < typename Model, index_t dimension >
        class VTMOutputImpl : public VTKModelOutputImpl< Model, dimension >
        {
        public:
            VTMOutputImpl( std::string_view filename, const Model& model )
                : VTKModelOutputImpl< Model, dimension >{ filename, model,
                      "vtkMultiBlockDataSet" }
            {
            }

        protected:
            index_t write_corners_lines( pugi::xml_node& object )
            {
                index_t counter{ 0 };
                auto corner_block = add_block( object, "corners", counter++ );
                this->write_components(
                    this->mesh().corners(), dataset_writer( corner_block ) );
                auto line_block = add_block( object, "lines", counter++ );
                this->write_components(
                    this->mesh().lines(), dataset_writer( line_block ) );
                return counter;
            }

            index_t write_corners_lines_surfaces( pugi::xml_node& object )
            {
                static_assert( dimension >= 2,
                    "[VTMOutputImpl::write_corners_lines_surfaces] Surfaces "
                    "are only written in 2D and 3D" );
                auto counter = write_corners_lines( object );
                auto surface_block = add_block( object, "surfaces", counter++ );
                this->write_components(
                    this->mesh().surfaces(), dataset_writer( surface_block ) );
                return counter;
            }

            void write_blocks( pugi::xml_node& object, index_t index )
            {
                static_assert( dimension == 3,
                    "[VTMOutputImpl::write_blocks] Blocks are only written "
                    "in 3D" );
                auto block_block = add_block( object, "blocks", index );
                this->write_components( this->mesh().blocks(),
                    [&block_block]( const Block3D& block, index_t counter,
                        const std::string& name, const std::string& file ) {
                        auto dataset = block_block.append_child( "DataSet" );
                        dataset.append_attribute( "index" ).set_value(
                            counter );
                        dataset.append_attribute( "file" ).set_value(
                            file.c_str() );
                        dataset.append_attribute( "name" ).set_value(
                            name.c_str() );
                        dataset.append_attribute( "uuid" ).set_value(
                            block.id().string().c_str() );
                    } );
            }

        private:
            static pugi::xml_node add_block(
                pugi::xml_node& object, const char* name, index_t index )
            {
                auto block = object.append_child( "Block" );
                block.append_attribute( "name" ).set_value( name );
                block.append_attribute( "index" ).set_value( index );
                return block;
            }

            static auto dataset_writer( pugi::xml_node block )
            {
                return [block]( const auto& component, index_t counter,
                           const std::string& name,
                           const std::string& file ) mutable {
                    auto dataset = block.append_child( "DataSet" );
                    dataset.append_attribute( "index" ).set_value( counter );
                    dataset.append_attribute( "name" ).set_value(
                        name.c_str() );
                    dataset.append_attribute( "uuid" ).set_value(
                        component.id().string().c_str() );
                    dataset.append_attribute( "file" ).set_value(
                        file.c_str() );
                };
            }
        };
    } // namespace detail
} // namespace geode
