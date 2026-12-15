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

#include <geode/tests_config.hpp>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include <pugixml.hpp>

#include <absl/strings/str_cat.h>
#include <absl/strings/str_join.h>

#include <geode/basic/assert.hpp>
#include <geode/basic/logger.hpp>

#include <geode/geometry/point.hpp>
#include <geode/geometry/vector.hpp>

#include <geode/mesh/builder/edged_curve_builder.hpp>
#include <geode/mesh/builder/point_set_builder.hpp>
#include <geode/mesh/builder/regular_grid_solid_builder.hpp>
#include <geode/mesh/builder/regular_grid_surface_builder.hpp>
#include <geode/mesh/core/coordinate_reference_system.hpp>
#include <geode/mesh/core/coordinate_reference_system_manager.hpp>
#include <geode/mesh/core/edged_curve.hpp>
#include <geode/mesh/core/mesh_factory.hpp>
#include <geode/mesh/core/point_set.hpp>
#include <geode/mesh/core/regular_grid_solid.hpp>
#include <geode/mesh/core/regular_grid_surface.hpp>

#include <geode/model/helpers/component_mesh_point3d.hpp>
#include <geode/model/helpers/convert_to_wire.hpp>
#include <geode/model/mixin/core/block.hpp>
#include <geode/model/mixin/core/corner.hpp>
#include <geode/model/mixin/core/line.hpp>
#include <geode/model/mixin/core/surface.hpp>
#include <geode/model/representation/builder/brep_builder.hpp>
#include <geode/model/representation/builder/section_builder.hpp>
#include <geode/model/representation/builder/wire_builder.hpp>
#include <geode/model/representation/core/brep.hpp>
#include <geode/model/representation/core/section.hpp>
#include <geode/model/representation/core/wire.hpp>
#include <geode/model/representation/io/brep_input.hpp>
#include <geode/model/representation/io/brep_output.hpp>
#include <geode/model/representation/io/section_input.hpp>
#include <geode/model/representation/io/section_output.hpp>
#include <geode/model/representation/io/wire_output.hpp>

#include <geode/io/mesh/common.hpp>
#include <geode/io/mesh/detail/vtk_crs.hpp>
#include <geode/io/model/common.hpp>

namespace
{
    void check_files(
        const std::vector< std::string >& files, geode::index_t nb_components )
    {
        geode::OpenGeodeIOModelException::test(
            files.size() == nb_components + 1,
            "VTM output should list the .vtm file and one file per "
            "component, got ",
            files.size(), " files for ", nb_components, " components" );
        for( const auto& file : files )
        {
            geode::OpenGeodeIOModelException::test(
                std::filesystem::exists( file ), "Listed file ", file,
                " should exist" );
        }
    }
    /// Checks that the files referenced by the .vtm file exist
    void check_vtm_references( std::string_view vtm_filename )
    {
        std::ifstream file{ geode::to_string( vtm_filename ) };
        const std::string content{ std::istreambuf_iterator< char >{ file },
            std::istreambuf_iterator< char >{} };
        constexpr std::string_view FILE_ATTRIBUTE{ "file=\"" };
        geode::index_t nb_references{ 0 };
        auto start = content.find( FILE_ATTRIBUTE );
        while( start != std::string::npos )
        {
            start += FILE_ATTRIBUTE.size();
            const auto end = content.find( '"', start );
            const auto referenced = content.substr( start, end - start );
            geode::OpenGeodeIOModelException::test(
                std::filesystem::exists( referenced ), "Referenced file ",
                referenced, " should exist" );
            nb_references++;
            start = content.find( FILE_ATTRIBUTE, end );
        }
        geode::OpenGeodeIOModelException::test(
            nb_references != 0, "The .vtm file should reference files" );
    }

    /// Saving must not change the global log level seen by other threads
    void test_log_level( const geode::BRep& brep )
    {
        geode::Logger::set_level( geode::Logger::LEVEL::info );
        std::atomic< bool > done{ false };
        std::thread saver{ [&brep, &done] {
            [[maybe_unused]] const auto files =
                geode::save_brep( brep, "log_level.vtm" );
            done = true;
        } };
        bool level_changed{ false };
        while( !done )
        {
            if( geode::Logger::level() != geode::Logger::LEVEL::info )
            {
                level_changed = true;
            }
        }
        saver.join();
        geode::OpenGeodeIOModelException::test( !level_changed,
            "Saving a VTM file should not change the global log level" );
    }

    /// A new export to the same path removes the pieces of the previous one
    void test_overwrite( const geode::BRep& brep )
    {
        const auto first_files = geode::save_brep( brep, "overwrite.vtm" );
        const std::string user_file{ "overwrite/user_file.vtp" };
        std::ofstream{ user_file } << "kept";
        geode::Section section;
        geode::SectionBuilder section_builder{ section };
        [[maybe_unused]] const auto& corner = section_builder.add_corner();
        const auto files = geode::save_section( section, "overwrite.vtm" );
        check_files( files, 1 );
        for( const auto& file : first_files )
        {
            if( file != "overwrite.vtm" )
            {
                geode::OpenGeodeIOModelException::test(
                    !std::filesystem::exists( file ), "Previous piece ", file,
                    " should be removed" );
            }
        }
        geode::OpenGeodeIOModelException::test(
            std::filesystem::exists( user_file ),
            "Files that are not pieces should be kept" );
        geode::index_t nb_files{ 0 };
        for( [[maybe_unused]] const auto& entry :
            std::filesystem::directory_iterator{ "overwrite" } )
        {
            nb_files++;
        }
        geode::OpenGeodeIOModelException::test( nb_files == 2,
            "Directory should hold the new piece and the user file, got ",
            nb_files, " files" );
    }

    void test_regular_grids()
    {
        geode::Section section;
        geode::SectionBuilder section_builder{ section };
        const auto& surface = section.surface(
            section_builder.add_surface( geode::MeshFactory::default_impl(
                geode::RegularGrid2D::type_name_static() ) ) );
        section_builder.surface_mesh_builder< geode::RegularGrid2D >( surface )
            ->initialize_grid( geode::Point2D{ { 0, 0 } }, { 2, 2 }, 1 );
        check_files( geode::save_section( section, "grid_section.vtm" ), 1 );
        check_vtm_references( "grid_section.vtm" );

        geode::BRep brep;
        geode::BRepBuilder brep_builder{ brep };
        const auto& block = brep.block(
            brep_builder.add_block( geode::MeshFactory::default_impl(
                geode::RegularGrid3D::type_name_static() ) ) );
        brep_builder.block_mesh_builder< geode::RegularGrid3D >( block )
            ->initialize_grid( geode::Point3D{ { 0, 0, 0 } }, { 2, 2, 2 }, 1 );
        check_files( geode::save_brep( brep, "grid_brep.vtm" ), 1 );
        check_vtm_references( "grid_brep.vtm" );
    }

    /// Reads the XML part of a written VTK file and its raw AppendedData
    struct VTKFileContent
    {
        explicit VTKFileContent( std::string_view filename )
        {
            std::ifstream file{ geode::to_string( filename ),
                std::ios::binary };
            content = std::string{ std::istreambuf_iterator< char >{ file },
                std::istreambuf_iterator< char >{} };
            constexpr std::string_view APPENDED{
                "<AppendedData encoding=\"raw\">_"
            };
            const auto appended = content.find( APPENDED );
            auto xml = content.substr( 0, content.find( "<AppendedData" ) );
            if( appended != std::string::npos )
            {
                appended_start = appended + APPENDED.size();
                xml.append( "</VTKFile>" );
            }
            geode::OpenGeodeIOModelException::test(
                static_cast< bool >(
                    document.load_buffer( xml.data(), xml.size() ) ),
                "[TEST] ", filename, " should be a valid XML file" );
            poly_data = document.child( "VTKFile" ).child( "PolyData" );
            geode::OpenGeodeIOModelException::test(
                static_cast< bool >( poly_data ), "[TEST] ", filename,
                " should be a PolyData file" );
        }

        pugi::xml_node point_data_array( std::string_view name ) const
        {
            return poly_data.child( "Piece" )
                .child( "PointData" )
                .find_child_by_attribute(
                    "DataArray", "Name", geode::to_string( name ).c_str() );
        }

        std::vector< double > float64_values(
            const pugi::xml_node& data_array ) const
        {
            geode::OpenGeodeIOModelException::test(
                static_cast< bool >( data_array )
                    && std::string_view{ data_array.attribute( "type" )
                               .value() }
                           == "Float64",
                "[TEST] Missing Float64 DataArray" );
            const auto start =
                appended_start + data_array.attribute( "offset" ).as_ullong();
            uint64_t nb_bytes{ 0 };
            content.copy( reinterpret_cast< char* >( &nb_bytes ),
                sizeof( nb_bytes ), start );
            std::vector< double > values( nb_bytes / sizeof( double ) );
            content.copy( reinterpret_cast< char* >( values.data() ), nb_bytes,
                start + sizeof( nb_bytes ) );
            return values;
        }

        std::vector< double > points() const
        {
            return float64_values( poly_data.child( "Piece" )
                    .child( "Points" )
                    .child( "DataArray" ) );
        }

        std::vector< std::string > field_data( std::string_view name ) const
        {
            return geode::detail::read_ascii_string_array(
                poly_data.child( "FieldData" )
                    .find_child_by_attribute( "DataArray", "Name",
                        geode::to_string( name ).c_str() ) );
        }

        std::string content;
        size_t appended_start{ 0 };
        pugi::xml_document document;
        pugi::xml_node poly_data;
    };

    geode::Point3D point3d(
        absl::Span< const double > values, geode::index_t vertex )
    {
        return geode::Point3D{ { values[3 * vertex], values[3 * vertex + 1],
            values[3 * vertex + 2] } };
    }

    /// Points are the native abscissas padded with zeros, the 3D positions
    /// are in the CRS3D_position_3D array, listed in the FieldData
    template < typename Mesh >
    void check_wire_component_file(
        const Mesh& mesh, const std::string& filename )
    {
        const VTKFileContent file{ filename };
        const auto points = file.points();
        const auto nb_vertices = mesh.nb_vertices();
        geode::OpenGeodeIOModelException::test(
            points.size() == 3 * nb_vertices, "[TEST] ", filename,
            " should have 3 coordinates per vertex" );
        const auto array_name = geode::detail::crs_array_name(
            3, geode::COMPONENT_MESH_3D_CRS_NAME );
        const auto positions =
            file.float64_values( file.point_data_array( array_name ) );
        geode::OpenGeodeIOModelException::test(
            positions.size() == 3 * nb_vertices, "[TEST] ", filename,
            " should have 3 ", array_name, " values per vertex" );
        const auto& crs = mesh.coordinate_reference_system_manager3D()
                              .find_coordinate_reference_system(
                                  geode::COMPONENT_MESH_3D_CRS_NAME );
        for( const auto v : geode::Range{ nb_vertices } )
        {
            geode::OpenGeodeIOModelException::test(
                point3d( points, v )
                    == geode::Point3D{ { mesh.point( v ).value( 0 ), 0, 0 } },
                "[TEST] Points of ", filename,
                " should be the native coordinates padded with zeros" );
            geode::OpenGeodeIOModelException::test(
                point3d( positions, v ) == crs.point( v ), "[TEST] Wrong ",
                array_name, " value in ", filename );
        }
        const auto crs_names = file.field_data( geode::detail::CRS_FIELD_DATA );
        geode::OpenGeodeIOModelException::test(
            crs_names == std::vector< std::string >{ array_name },
            "[TEST] Wrong OpenGeode_CRS FieldData in ", filename, ": ",
            absl::StrJoin( crs_names, ", " ) );
        const auto active_names =
            file.field_data( geode::detail::ACTIVE_CRS_FIELD_DATA );
        geode::OpenGeodeIOModelException::test(
            active_names
                == std::vector< std::string >{ geode::detail::crs_array_name(
                    1, geode::detail::DEFAULT_CRS_NAME ) },
            "[TEST] Wrong OpenGeode_active_CRS FieldData in ", filename, ": ",
            absl::StrJoin( active_names, ", " ) );
    }

    /// Checks the .vtm blocks: corners and lines only
    void check_wire_blocks( std::string_view filename, const geode::Wire& wire )
    {
        pugi::xml_document document;
        geode::OpenGeodeIOModelException::test(
            static_cast< bool >(
                document.load_file( geode::to_string( filename ).c_str() ) ),
            "[TEST] Cannot parse ", filename );
        const auto multiblock =
            document.child( "VTKFile" ).child( "vtkMultiBlockDataSet" );
        std::vector< std::string > names;
        std::vector< geode::index_t > nb_datasets;
        for( const auto& block : multiblock.children( "Block" ) )
        {
            names.emplace_back( block.attribute( "name" ).value() );
            const auto datasets = block.children( "DataSet" );
            nb_datasets.push_back( static_cast< geode::index_t >(
                std::distance( datasets.begin(), datasets.end() ) ) );
        }
        geode::OpenGeodeIOModelException::test(
            names == std::vector< std::string >{ "corners", "lines" },
            "[TEST] A Wire should be written with corners and lines blocks "
            "only, got ",
            absl::StrJoin( names, ", " ) );
        geode::OpenGeodeIOModelException::test(
            nb_datasets
                == std::vector< geode::index_t >{ wire.nb_corners(),
                    wire.nb_lines() },
            "[TEST] Wire blocks should hold every corner and line" );
    }

    geode::Wire create_trajectory_wire()
    {
        auto curve = geode::EdgedCurve3D::create();
        auto builder = geode::EdgedCurveBuilder3D::create( *curve );
        builder->create_point( geode::Point3D{ { 0, 0, 0 } } );
        builder->create_point( geode::Point3D{ { 3, 0, 0 } } );
        builder->create_point( geode::Point3D{ { 3, 4, 0 } } );
        builder->create_point( geode::Point3D{ { 3, 4, 12 } } );
        builder->create_edge( 0, 1 );
        builder->create_edge( 1, 2 );
        builder->create_edge( 2, 3 );
        const std::array< geode::index_t, 1 > corner_vertices{ 2 };
        return geode::convert_curve_into_wire( *curve, corner_vertices );
    }

    void test_wire()
    {
        const auto wire = create_trajectory_wire();
        geode::OpenGeodeIOModelException::test(
            wire.nb_corners() == 3 && wire.nb_lines() == 2,
            "[TEST] Trajectory wire should have 3 corners and 2 lines" );
        check_files( geode::save_wire( wire, "wire.vtm" ),
            wire.nb_corners() + wire.nb_lines() );
        check_vtm_references( "wire.vtm" );
        check_wire_blocks( "wire.vtm", wire );
        for( const auto& corner : wire.corners() )
        {
            check_wire_component_file( corner.mesh(),
                absl::StrCat( "wire/Corner_", corner.id().string(), ".vtp" ) );
        }
        for( const auto& line : wire.lines() )
        {
            check_wire_component_file( line.mesh(),
                absl::StrCat( "wire/Line_", line.id().string(), ".vtp" ) );
        }
    }

    /// A Wire with only its native coordinates is written without CRS array
    void test_wire_without_crs()
    {
        geode::Wire wire;
        geode::WireBuilder builder{ wire };
        const auto& corner = wire.corner( builder.add_corner() );
        builder.corner_mesh_builder( corner )->create_point(
            geode::Point1D{ { 0 } } );
        const auto& line = wire.line( builder.add_line() );
        auto line_builder = builder.line_mesh_builder( line );
        line_builder->create_point( geode::Point1D{ { 0 } } );
        line_builder->create_point( geode::Point1D{ { 5 } } );
        line_builder->create_edge( 0, 1 );
        builder.add_corner_line_boundary_relationship( corner, line );
        check_files( geode::save_wire( wire, "wire_no_crs.vtm" ), 2 );
        check_vtm_references( "wire_no_crs.vtm" );
        check_wire_blocks( "wire_no_crs.vtm", wire );
        const VTKFileContent file{ absl::StrCat(
            "wire_no_crs/Line_", line.id().string(), ".vtp" ) };
        const auto points = file.points();
        geode::OpenGeodeIOModelException::test(
            points == std::vector< double >{ 0, 0, 0, 5, 0, 0 },
            "[TEST] Points should be the native coordinates padded with "
            "zeros" );
        geode::OpenGeodeIOModelException::test(
            file.field_data( geode::detail::CRS_FIELD_DATA ).empty(),
            "[TEST] A Wire without extra CRS should not list CRS arrays" );
        for( const auto& data_array : file.poly_data.child( "Piece" )
                 .child( "PointData" )
                 .children( "DataArray" ) )
        {
            geode::OpenGeodeIOModelException::test(
                !geode::detail::parse_crs_array_name(
                    data_array.attribute( "Name" ).value() ),
                "[TEST] A Wire without extra CRS should have no CRS array" );
        }
    }
} // namespace

int main()
{
    try
    {
        geode::OpenGeodeIOMeshLibrary::initialize();
        geode::OpenGeodeIOModelLibrary::initialize();

        const auto brep_filename =
            absl::StrCat( geode::DATA_PATH, "mss.og_brep" );
        auto brep =
            geode::load_one( geode::load_brep( brep_filename ), brep_filename );
        const auto filename = absl::StrCat( "mss.vtm" );
        check_files( geode::save_brep( brep, filename ),
            brep.nb_corners() + brep.nb_lines() + brep.nb_surfaces()
                + brep.nb_blocks() );
        const auto section_filename =
            absl::StrCat( geode::DATA_PATH, "mss_cut_section.og_sctn" );
        auto section = geode::load_one(
            geode::load_section( section_filename ), section_filename );
        const auto filename2 = absl::StrCat( "mss_cut_section.vtm" );
        check_files( geode::save_section( section, filename2 ),
            section.nb_corners() + section.nb_lines() + section.nb_surfaces() );
        check_vtm_references( filename );
        check_vtm_references( filename2 );
        test_regular_grids();
        test_overwrite( brep );
        test_log_level( brep );
        test_wire();
        test_wire_without_crs();

        geode::Logger::info( "TEST SUCCESS" );
        return 0;
    }
    catch( ... )
    {
        return geode::geode_lippincott();
    }
}
