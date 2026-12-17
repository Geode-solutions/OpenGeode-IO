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

#include <geode/io/mesh/common.hpp>

#include <fstream>
#include <optional>

#include <pugixml.hpp>

#include <geode/basic/attribute_manager.hpp>
#include <geode/basic/logger.hpp>

#include <geode/geometry/point.hpp>

#include <geode/mesh/builder/coordinate_reference_system_manager_builder.hpp>
#include <geode/mesh/builder/coordinate_reference_system_managers_builder.hpp>
#include <geode/mesh/core/attribute_coordinate_reference_system.hpp>
#include <geode/mesh/core/coordinate_reference_system_manager.hpp>

#include <geode/io/mesh/detail/vtk_crs.hpp>
#include <geode/io/mesh/detail/vtk_input.hpp>

namespace geode
{
    namespace detail
    {
        // Cells stored as flat vertices and end offsets
        class VTKCells
        {
        public:
            VTKCells( std::vector< index_t > vertices,
                std::vector< int64_t > offsets )
                : vertices_{ std::move( vertices ) },
                  offsets_{ std::move( offsets ) }
            {
            }

            index_t size() const
            {
                return static_cast< index_t >( offsets_.size() );
            }

            absl::Span< const index_t > operator[]( index_t cell ) const
            {
                const auto begin =
                    cell == 0 ? size_t{ 0 }
                              : static_cast< size_t >( offsets_[cell - 1] );
                const auto end = static_cast< size_t >( offsets_[cell] );
                return absl::MakeConstSpan( vertices_ )
                    .subspan( begin, end - begin );
            }

        private:
            std::vector< index_t > vertices_;
            std::vector< int64_t > offsets_;
        };

        template < typename Mesh >
        class VTKMeshInputImpl : public VTKInputImpl< Mesh >
        {
            using MeshBuilder = typename Mesh::Builder;

        protected:
            VTKMeshInputImpl( std::string_view filename,
                const MeshImpl& impl,
                const char* type )
                : VTKInputImpl< Mesh >{ filename, type }, impl_{ impl }
            {
            }

            MeshBuilder& builder()
            {
                return *mesh_builder_;
            }

            bool are_cell_vertices_valid( absl::Span< const index_t > vertices )
            {
                const auto nb_vertices = this->mesh().nb_vertices();
                return absl::c_all_of( vertices, [nb_vertices]( index_t v ) {
                    return v < nb_vertices;
                } );
            }

            void warn_invalid_cells( index_t nb_invalid_cells )
            {
                if( nb_invalid_cells == 0 )
                {
                    return;
                }
                Logger::warning( "[VTKInput] ", nb_invalid_cells,
                    " cell(s) referencing vertices out of range (number of "
                    "vertices: ",
                    this->mesh().nb_vertices(), ") have been skipped" );
            }

            void warn_wrong_size_cells( index_t nb_wrong_size_cells )
            {
                if( nb_wrong_size_cells == 0 )
                {
                    return;
                }
                Logger::warning( "[VTKInput] ", nb_wrong_size_cells,
                    " cell(s) with a number of vertices inconsistent with "
                    "their type have been skipped" );
            }

            VTKCells get_cell_vertices(
                absl::Span< const int64_t > connectivity,
                std::vector< int64_t > offsets ) const
            {
                int64_t prev_offset{ 0 };
                const auto nb_connectivity =
                    static_cast< int64_t >( connectivity.size() );
                for( const auto p : Indices{ offsets } )
                {
                    const auto cur_offset = offsets[p];
                    OpenGeodeIOMeshException::check_exception(
                        cur_offset >= prev_offset
                            && cur_offset <= nb_connectivity,
                        nullptr, OpenGeodeException::TYPE::data,
                        "[VTKInput::get_cell_vertices] Invalid offset ",
                        cur_offset, " for cell ", p,
                        " (previous offset: ", prev_offset,
                        ", connectivity size: ", nb_connectivity, ")" );
                    prev_offset = cur_offset;
                }
                std::vector< index_t > vertices(
                    static_cast< size_t >( prev_offset ) );
                for( const auto v : Indices{ vertices } )
                {
                    vertices[v] = piece_vertex( connectivity[v] );
                }
                return VTKCells{ std::move( vertices ), std::move( offsets ) };
            }

            // Converts a vertex index of the current piece into a mesh vertex
            // index, NO_ID if the index is out of the piece range
            index_t piece_vertex( int64_t vertex ) const
            {
                if( vertex < 0 || vertex >= piece_nb_vertices_ )
                {
                    return NO_ID;
                }
                return static_cast< index_t >( vertex );
            }

        private:
            // CRS array listed in the OpenGeode_CRS FieldData
            struct CRSArray
            {
                std::string array_name;
                local_index_t dimension;
                std::string name;
            };

            // OpenGeode CRS metadata stored in the dataset FieldData
            struct CRSMetadata
            {
                // Listed CRS arrays whose name is a valid CRS array name
                std::vector< CRSArray > crs_arrays;
                // Active 3D CRS, if it is not the default CRS
                std::optional< std::string > active_name;
            };

            void read_vtk_object( const pugi::xml_node& vtk_object ) final
            {
                const auto crs_metadata =
                    read_crs_metadata( vtk_object.child( "FieldData" ) );
                for( const auto& piece : vtk_object.children( "Piece" ) )
                {
                    this->add_mesh( Mesh::create( impl_ ) );
                    mesh_builder_ = MeshBuilder::create( this->mesh() );
                    read_vtk_points( piece, crs_metadata );
                    read_vtk_cells( piece );
                }
            }

            CRSMetadata read_crs_metadata( const pugi::xml_node& field_data )
            {
                CRSMetadata crs_metadata;
                for( auto& array_name :
                    read_string_field_data( field_data, CRS_FIELD_DATA ) )
                {
                    auto crs = parse_crs_array_name( array_name );
                    if( !crs )
                    {
                        warn_unparseable_crs_name( CRS_FIELD_DATA, array_name );
                        continue;
                    }
                    crs_metadata.crs_arrays.push_back(
                        { std::move( array_name ), crs->first,
                            std::move( crs->second ) } );
                }
                const auto active_names =
                    read_string_field_data( field_data, ACTIVE_CRS_FIELD_DATA );
                if( active_names.empty() )
                {
                    return crs_metadata;
                }
                auto active = parse_crs_array_name( active_names.front() );
                if( !active )
                {
                    warn_unparseable_crs_name(
                        ACTIVE_CRS_FIELD_DATA, active_names.front() );
                    return crs_metadata;
                }
                if( active->first == 3 && active->second != DEFAULT_CRS_NAME )
                {
                    crs_metadata.active_name = std::move( active->second );
                }
                return crs_metadata;
            }

            static void warn_unparseable_crs_name(
                std::string_view field_data_name, std::string_view array_name )
            {
                Logger::warning( "[VTKInput::read_crs_metadata] ",
                    field_data_name, " lists ", array_name,
                    " which is not a CRS array name: it has been ignored" );
            }

            // Reads a String array of the FieldData, stored either in an
            // <Array> element (VTK and current OpenGeode exports) or in a
            // <DataArray> element (former OpenGeode exports). Metadata that
            // cannot be read are ignored with a warning.
            std::vector< std::string > read_string_field_data(
                const pugi::xml_node& field_data, std::string_view name ) const
            {
                const auto data = find_field_data_array( field_data, name );
                if( !data )
                {
                    return {};
                }
                if( !this->is_appended_offset_valid( data ) )
                {
                    Logger::warning( "[VTKInput::read_string_field_data] ",
                        name,
                        " has an invalid appended data offset and has been "
                        "ignored" );
                    return {};
                }
                try
                {
                    if( this->match(
                            data.attribute( "format" ).value(), "ascii" ) )
                    {
                        return read_ascii_string_array( data );
                    }
                    // Binary and appended String arrays store the bytes of
                    // each string ended by a 0
                    return split_string_array_bytes(
                        this->template read_data_array< uint8_t >(
                            data, "UInt8" ) );
                }
                catch( const OpenGeodeException& exception )
                {
                    Logger::warning( "[VTKInput::read_string_field_data] ",
                        name, " cannot be read and has been ignored: ",
                        exception.what() );
                    return {};
                }
            }

            static pugi::xml_node find_field_data_array(
                const pugi::xml_node& field_data, std::string_view name )
            {
                const auto name_string = to_string( name );
                if( const auto data = field_data.find_child_by_attribute(
                        "DataArray", "Name", name_string.c_str() ) )
                {
                    return data;
                }
                // VTK XML writer and OpenGeode store String arrays in <Array>
                // elements
                return field_data.find_child_by_attribute(
                    "Array", "Name", name_string.c_str() );
            }

            void is_vtk_object_loadable( const pugi::xml_node& vtk_object,
                std::vector< Percentage >& percentages ) const final
            {
                for( const auto& piece : vtk_object.children( "Piece" ) )
                {
                    percentages.emplace_back( is_vtk_cells_loadable( piece ) );
                }
            }

            void read_vtk_points(
                const pugi::xml_node& piece, const CRSMetadata& crs_metadata )
            {
                const auto nb_points =
                    this->read_attribute( piece, "NumberOfPoints" );
                build_points( piece, nb_points );
                piece_nb_vertices_ = nb_points;
                const auto point_data = piece.child( "PointData" );
                absl::flat_hash_set< std::string > crs_array_names;
                for( const auto& crs_array : crs_metadata.crs_arrays )
                {
                    crs_array_names.insert( crs_array.array_name );
                }
                this->read_data( point_data, DataMapping{ nb_points },
                    this->mesh().vertex_attribute_manager(), crs_array_names );
                build_crs( point_data, crs_metadata, nb_points );
            }

            void build_crs( const pugi::xml_node& point_data,
                const CRSMetadata& crs_metadata,
                index_t nb_points )
            {
                static_assert( Mesh::dim == 3,
                    "[VTKInput::build_crs] Only 3D meshes are supported" );
                CoordinateReferenceSystemManagersBuilder3D crs_builder{
                    this->mesh()
                };
                const auto& active_name = crs_metadata.active_name;
                // The active CRS coordinates are the <Points>, still stored in
                // the default CRS at this stage
                if( active_name
                    && !this->mesh()
                        .coordinate_reference_system_manager3D()
                        .coordinate_reference_system_exists( *active_name ) )
                {
                    auto main_builder =
                        crs_builder
                            .coordinate_reference_system_manager_builder3D();
                    register_crs< 3 >( main_builder, *active_name );
                    const auto& points =
                        this->mesh()
                            .coordinate_reference_system_manager3D()
                            .find_coordinate_reference_system(
                                DEFAULT_CRS_NAME );
                    auto& active_crs = main_builder.coordinate_reference_system(
                        *active_name );
                    for( const auto v : Range{ nb_points } )
                    {
                        active_crs.set_point( v, points.point( v ) );
                    }
                }
                for( const auto& crs_array : crs_metadata.crs_arrays )
                {
                    const auto& array_name = crs_array.array_name;
                    const auto data = point_data.find_child_by_attribute(
                        "DataArray", "Name", array_name.c_str() );
                    // Without points, the writer stores no CRS array: the
                    // listed CRS is then registered without points
                    std::vector< double > coordinates;
                    if( data )
                    {
                        coordinates =
                            this->template read_data_array< double >( data );
                    }
                    else if( nb_points != 0 )
                    {
                        Logger::warning( "[VTKInput::build_crs] DataArray ",
                            array_name,
                            " is missing from PointData and has been "
                            "skipped" );
                        continue;
                    }
                    if( coordinates.size()
                        != 3 * static_cast< size_t >( nb_points ) )
                    {
                        Logger::warning( "[VTKInput::build_crs] DataArray ",
                            array_name, " has ", coordinates.size(),
                            " values instead of ", 3 * nb_points,
                            " and has been skipped" );
                        continue;
                    }
                    const auto& name = crs_array.name;
                    if( crs_array.dimension == 1 )
                    {
                        set_crs_points< 1 >(
                            this->mesh()
                                .coordinate_reference_system_manager1D(),
                            crs_builder
                                .coordinate_reference_system_manager_builder1D(),
                            name, coordinates, nb_points );
                    }
                    else if( crs_array.dimension == 2 )
                    {
                        set_crs_points< 2 >(
                            this->mesh()
                                .coordinate_reference_system_manager2D(),
                            crs_builder
                                .coordinate_reference_system_manager_builder2D(),
                            name, coordinates, nb_points );
                    }
                    else
                    {
                        set_crs_points< 3 >(
                            this->mesh()
                                .coordinate_reference_system_manager3D(),
                            crs_builder
                                .coordinate_reference_system_manager_builder3D(),
                            name, coordinates, nb_points );
                    }
                }
                if( !active_name )
                {
                    return;
                }
                auto main_builder =
                    crs_builder.coordinate_reference_system_manager_builder3D();
                main_builder.set_active_coordinate_reference_system(
                    *active_name );
                if( absl::c_none_of( crs_metadata.crs_arrays,
                        []( const CRSArray& crs_array ) {
                            return crs_array.dimension == 3
                                   && crs_array.name == DEFAULT_CRS_NAME;
                        } ) )
                {
                    delete_default_crs( main_builder );
                }
            }

            // Deletes the default CRS and its vertex attribute
            void delete_default_crs(
                CoordinateReferenceSystemManagerBuilder3D& main_builder )
            {
                const auto* default_crs =
                    dynamic_cast< const AttributeCoordinateReferenceSystem3D* >(
                        &this->mesh()
                            .coordinate_reference_system_manager3D()
                            .find_coordinate_reference_system(
                                DEFAULT_CRS_NAME ) );
                std::optional< uuid > attribute_id;
                if( default_crs )
                {
                    attribute_id = default_crs->attribute_id();
                }
                main_builder.delete_coordinate_reference_system(
                    DEFAULT_CRS_NAME );
                if( attribute_id )
                {
                    this->mesh().vertex_attribute_manager().delete_attribute(
                        attribute_id.value() );
                }
            }

            template < index_t dimension >
            void register_crs(
                CoordinateReferenceSystemManagerBuilder< dimension >& builder,
                std::string_view name )
            {
                builder.register_coordinate_reference_system(
                    name, std::make_shared<
                              AttributeCoordinateReferenceSystem< dimension > >(
                              this->mesh().vertex_attribute_manager(), name ) );
            }

            template < index_t dimension >
            void set_crs_points(
                const CoordinateReferenceSystemManager< dimension >& manager,
                CoordinateReferenceSystemManagerBuilder< dimension > builder,
                std::string_view name,
                absl::Span< const double > coordinates,
                index_t nb_points )
            {
                if( !manager.coordinate_reference_system_exists( name ) )
                {
                    register_crs< dimension >( builder, name );
                }
                auto& crs = builder.coordinate_reference_system( name );
                for( const auto v : Range{ nb_points } )
                {
                    Point< dimension > point;
                    for( const auto c : LRange{ dimension } )
                    {
                        point.set_value( c, coordinates[3 * v + c] );
                    }
                    crs.set_point( v, point );
                }
            }

            virtual void read_vtk_cells( const pugi::xml_node& piece ) = 0;

            virtual Percentage is_vtk_cells_loadable(
                const pugi::xml_node& piece ) const = 0;

            void build_points( const pugi::xml_node& piece, index_t nb_points )
            {
                if( nb_points == 0 )
                {
                    // An empty piece may have no Points DataArray
                    return;
                }
                const auto points = read_points( piece, nb_points );
                this->builder().create_vertices( nb_points );
                for( const auto p : Range{ nb_points } )
                {
                    this->builder().set_point( p, points[p] );
                }
            }

            template < typename T >
            absl::FixedArray< Point3D > get_points(
                const std::vector< T >& coords )
            {
                OpenGeodeIOMeshException::check_exception(
                    coords.size() % 3 == 0, nullptr,
                    OpenGeodeException::TYPE::data,
                    "[VTKInput::get_points] Number of coordinates is not "
                    "multiple of 3" );
                const auto nb_points = coords.size() / 3;
                absl::FixedArray< Point3D > points( nb_points );
                for( const auto p : Range{ nb_points } )
                {
                    for( const auto c : Range{ 3 } )
                    {
                        points[p].set_value( c, coords[3 * p + c] );
                    }
                }
                return points;
            }

            absl::FixedArray< Point3D > read_points(
                const pugi::xml_node& piece, index_t nb_points )
            {
                const auto points =
                    piece.child( "Points" ).child( "DataArray" );
                const auto nb_components =
                    this->read_attribute( points, "NumberOfComponents" );
                const auto type = points.attribute( "type" ).value();
                OpenGeodeIOMeshException::check_exception(
                    this->match( type, "Float32" )
                        || this->match( type, "Float64" ),
                    nullptr, OpenGeodeException::TYPE::data,
                    "[VTKInput::read_points] Cannot read points of type ", type,
                    ". Only Float32 and Float64 are accepted" );
                OpenGeodeIOMeshException::check_exception( nb_components == 3,
                    nullptr, OpenGeodeException::TYPE::data,
                    "[VTKInput::read_points] Trying to import 2D VTK object "
                    "into a 3D Surface is not allowed" );
                const auto coords =
                    this->template read_data_array< double >( points );
                OpenGeodeIOMeshException::check_exception(
                    coords.size() == 3 * nb_points, nullptr,
                    OpenGeodeException::TYPE::data,
                    "[VTKInput::read_points] Wrong number of coordinates" );
                return get_points( coords );
            }

        private:
            MeshImpl impl_;
            std::unique_ptr< MeshBuilder > mesh_builder_;
            int64_t piece_nb_vertices_{ 0 };
        }; // namespace detail
    } // namespace detail
} // namespace geode
