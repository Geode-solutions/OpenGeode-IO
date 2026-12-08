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
#include <utility>
#include <vector>

#include <async++.h>

#include <absl/container/fixed_array.h>
#include <absl/strings/ascii.h>
#include <absl/strings/match.h>

#include <geode/basic/detail/geode_output_impl.hpp>
#include <geode/basic/filename.hpp>
#include <geode/basic/range.hpp>
#include <geode/basic/uuid.hpp>

#include <geode/mesh/core/edged_curve.hpp>
#include <geode/mesh/core/point_set.hpp>
#include <geode/mesh/core/polygonal_surface.hpp>
#include <geode/mesh/core/regular_grid_surface.hpp>
#include <geode/mesh/core/triangulated_surface.hpp>
#include <geode/mesh/io/edged_curve_output.hpp>
#include <geode/mesh/io/point_set_output.hpp>
#include <geode/mesh/io/polygonal_surface_output.hpp>
#include <geode/mesh/io/regular_grid_output.hpp>
#include <geode/mesh/io/triangulated_surface_output.hpp>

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

        template < typename Model, index_t dimension >
        class VTMOutputImpl : public VTKOutputImpl< Model >
        {
        public:
            VTMOutputImpl( std::string_view filename, const Model& brep )
                : VTKOutputImpl< Model >{ filename, brep,
                      "vtkMultiBlockDataSet" },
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

            std::vector< std::string > files()
            {
                return std::move( files_ );
            }

        protected:
            index_t write_corners_lines_surfaces( pugi::xml_node& object )
            {
                index_t counter{ 0 };
                auto corner_block = object.append_child( "Block" );
                corner_block.append_attribute( "name" ).set_value( "corners" );
                corner_block.append_attribute( "index" ).set_value( counter++ );
                write_corners( corner_block );
                auto line_block = object.append_child( "Block" );
                line_block.append_attribute( "name" ).set_value( "lines" );
                line_block.append_attribute( "index" ).set_value( counter++ );
                write_lines( line_block );
                auto surface_block = object.append_child( "Block" );
                surface_block.append_attribute( "name" ).set_value(
                    "surfaces" );
                surface_block.append_attribute( "index" ).set_value(
                    counter++ );
                write_surfaces( surface_block );
                return counter;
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

        private:
            /*!
             * Removes the pieces written by a previous export to the same
             * path: the new .vtm file would not reference them. Other files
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

            void write_corners( pugi::xml_node& corner_block )
            {
                index_t counter{ 0 };
                absl::FixedArray< async::task< void > > tasks(
                    this->mesh().nb_corners() );
                absl::FixedArray< uuid > corner_ids(
                    this->mesh().nb_corners() );
                index_t corner_count{ 0 };
                for( const auto& corner : this->mesh().corners() )
                {
                    corner_ids[corner_count++] = corner.id();
                }
                absl::c_sort( corner_ids );
                absl::flat_hash_set< std::string > corner_name_counter;
                for( const auto& id : corner_ids )
                {
                    const auto& corner = this->mesh().corner( id );
                    auto dataset = corner_block.append_child( "DataSet" );
                    dataset.append_attribute( "index" ).set_value( counter );
                    const auto name =
                        corner.name().value_or( corner.id().string() );
                    const auto [_, is_new] =
                        corner_name_counter.emplace( name );
                    if( is_new )
                    {
                        dataset.append_attribute( "name" ).set_value(
                            name.c_str() );
                    }
                    else
                    {
                        dataset.append_attribute( "name" ).set_value(
                            absl::StrCat( name, "_", counter ).c_str() );
                    }
                    dataset.append_attribute( "uuid" ).set_value(
                        corner.id().string().c_str() );
                    const auto filename = absl::StrCat(
                        prefix_, "/Corner_", corner.id().string(), ".vtp" );
                    dataset.append_attribute( "file" ).set_value(
                        filename.c_str() );
                    add_file( absl::StrCat( files_directory_, "/Corner_",
                        corner.id().string(), ".vtp" ) );

                    tasks[counter++] = async::spawn( [&corner, this] {
                        const auto& mesh = corner.mesh();
                        const auto file = absl::StrCat( files_directory_,
                            "/Corner_", corner.id().string(), ".vtp" );
                        write_component_mesh<
                            PointSetOutputFactory< dimension > >( mesh, file );
                    } );
                }
                auto all_tasks = async::when_all( tasks.begin(), tasks.end() );
                all_tasks.wait();
                for( auto& task : all_tasks.get() )
                {
                    task.get();
                }
            }

            void write_lines( pugi::xml_node& line_block )
            {
                index_t counter{ 0 };
                absl::FixedArray< async::task< void > > tasks(
                    this->mesh().nb_lines() );
                absl::FixedArray< uuid > line_ids( this->mesh().nb_lines() );
                index_t line_count{ 0 };
                for( const auto& line : this->mesh().lines() )
                {
                    line_ids[line_count++] = line.id();
                }
                absl::c_sort( line_ids );
                absl::flat_hash_set< std::string > line_name_counter;
                for( const auto& id : line_ids )
                {
                    const auto& line = this->mesh().line( id );
                    auto dataset = line_block.append_child( "DataSet" );
                    dataset.append_attribute( "index" ).set_value( counter );
                    const auto name =
                        line.name().value_or( line.id().string() );
                    const auto [_, is_new] = line_name_counter.emplace( name );
                    if( is_new )
                    {
                        dataset.append_attribute( "name" ).set_value(
                            name.c_str() );
                    }
                    else
                    {
                        dataset.append_attribute( "name" ).set_value(
                            absl::StrCat( name, "_", counter ).c_str() );
                    }
                    dataset.append_attribute( "uuid" ).set_value(
                        line.id().string().c_str() );
                    const auto filename = absl::StrCat(
                        prefix_, "/Line_", line.id().string(), ".vtp" );
                    dataset.append_attribute( "file" ).set_value(
                        filename.c_str() );
                    add_file( absl::StrCat( files_directory_, "/Line_",
                        line.id().string(), ".vtp" ) );

                    tasks[counter++] = async::spawn( [&line, this] {
                        const auto& mesh = line.mesh();
                        const auto file = absl::StrCat( files_directory_,
                            "/Line_", line.id().string(), ".vtp" );
                        write_component_mesh<
                            EdgedCurveOutputFactory< dimension > >(
                            mesh, file );
                    } );
                }
                auto all_tasks = async::when_all( tasks.begin(), tasks.end() );
                all_tasks.wait();
                for( auto& task : all_tasks.get() )
                {
                    task.get();
                }
            }

            void write_surfaces( pugi::xml_node& surface_block )
            {
                index_t counter{ 0 };
                absl::FixedArray< async::task< void > > tasks(
                    this->mesh().nb_surfaces() );
                absl::FixedArray< uuid > surface_ids(
                    this->mesh().nb_surfaces() );
                index_t surface_count{ 0 };
                for( const auto& surface : this->mesh().surfaces() )
                {
                    surface_ids[surface_count++] = surface.id();
                }
                absl::c_sort( surface_ids );
                absl::flat_hash_set< std::string > surface_name_counter;
                for( const auto& id : surface_ids )
                {
                    const auto& surface = this->mesh().surface( id );
                    auto dataset = surface_block.append_child( "DataSet" );
                    dataset.append_attribute( "index" ).set_value( counter );
                    const auto name =
                        surface.name().value_or( surface.id().string() );
                    const auto [_, is_new] =
                        surface_name_counter.emplace( name );
                    if( is_new )
                    {
                        dataset.append_attribute( "name" ).set_value(
                            name.c_str() );
                    }
                    else
                    {
                        dataset.append_attribute( "name" ).set_value(
                            absl::StrCat( name, "_", counter ).c_str() );
                    }
                    dataset.append_attribute( "uuid" ).set_value(
                        surface.id().string().c_str() );
                    // Regular grids are written as VTK image data
                    const auto* extension =
                        dynamic_cast< const RegularGrid2D* >( &surface.mesh() )
                            ? ".vti"
                            : ".vtp";
                    const auto filename = absl::StrCat( prefix_, "/Surface_",
                        surface.id().string(), extension );
                    dataset.append_attribute( "file" ).set_value(
                        filename.c_str() );
                    add_file( absl::StrCat( files_directory_, "/Surface_",
                        surface.id().string(), extension ) );

                    tasks[counter++] = async::spawn( [&surface, extension,
                                                         this] {
                        const auto& mesh = surface.mesh();
                        const auto file = absl::StrCat( files_directory_,
                            "/Surface_", surface.id().string(), extension );
                        if( const auto* triangulated = dynamic_cast<
                                const TriangulatedSurface< dimension >* >(
                                &mesh ) )
                        {
                            write_component_mesh<
                                TriangulatedSurfaceOutputFactory< dimension > >(
                                *triangulated, file );
                        }
                        else if( const auto* polygonal = dynamic_cast<
                                     const PolygonalSurface< dimension >* >(
                                     &mesh ) )
                        {
                            write_component_mesh<
                                PolygonalSurfaceOutputFactory< dimension > >(
                                *polygonal, file );
                        }
                        else if( const auto* grid =
                                     dynamic_cast< const RegularGrid2D* >(
                                         &mesh ) )
                        {
                            write_component_mesh< RegularGridOutputFactory2D >(
                                *grid, file );
                        }
                        else
                        {
                            throw geode::OpenGeodeIOModelException{ nullptr,
                                geode::OpenGeodeException::TYPE::internal,
                                "[Surfaces::save_surfaces] Cannot find the "
                                "explicit SurfaceMesh type" };
                        }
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
            std::string files_directory_;
            std::vector< std::string > files_;
            std::string prefix_;
        };
    } // namespace detail
} // namespace geode