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

#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include <pugixml.hpp>

#include <absl/algorithm/container.h>
#include <absl/strings/ascii.h>
#include <absl/strings/escaping.h>
#include <absl/strings/match.h>
#include <absl/strings/str_cat.h>

#include <geode/basic/assert.hpp>
#include <geode/basic/logger.hpp>

#include <geode/geometry/point.hpp>
#include <geode/geometry/vector.hpp>

#include <geode/mesh/builder/edged_curve_builder.hpp>
#include <geode/mesh/builder/point_set_builder.hpp>
#include <geode/mesh/builder/regular_grid_solid_builder.hpp>
#include <geode/mesh/core/edged_curve.hpp>
#include <geode/mesh/core/mesh_factory.hpp>
#include <geode/mesh/core/regular_grid_solid.hpp>

#include <geode/model/helpers/component_mesh_point3d.hpp>
#include <geode/model/helpers/convert_to_wire.hpp>
#include <geode/model/mixin/core/block.hpp>
#include <geode/model/mixin/core/corner.hpp>
#include <geode/model/mixin/core/corner_collection.hpp>
#include <geode/model/mixin/core/line.hpp>
#include <geode/model/mixin/core/line_collection.hpp>
#include <geode/model/mixin/core/model_boundary.hpp>
#include <geode/model/mixin/core/surface.hpp>
#include <geode/model/mixin/core/surface_collection.hpp>
#include <geode/model/representation/builder/brep_builder.hpp>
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
            "VTPC output should list the .vtpc file and one file per "
            "component, got ",
            files.size(), " files for ", nb_components, " components" );
        for( const auto& file : files )
        {
            geode::OpenGeodeIOModelException::test(
                std::filesystem::exists( file ), "Listed file ", file,
                " should exist" );
        }
    }

    struct VTPCContent
    {
        pugi::xml_document file;
        pugi::xml_document assembly;
        pugi::xml_node collection;
        geode::index_t nb_partitions{ 0 };
    };

    void load_vtpc( std::string_view filename, VTPCContent& content )
    {
        geode::OpenGeodeIOModelException::test(
            static_cast< bool >( content.file.load_file(
                geode::to_string( filename ).c_str() ) ),
            "Cannot parse ", filename );
        content.collection = content.file.child( "VTKFile" )
                                 .child( "vtkPartitionedDataSetCollection" );
        geode::OpenGeodeIOModelException::test(
            static_cast< bool >( content.collection ),
            "Missing vtkPartitionedDataSetCollection node in ", filename );
        for( const auto& partitions :
            content.collection.children( "Partitions" ) )
        {
            geode::OpenGeodeIOModelException::test(
                partitions.attribute( "index" ).as_uint()
                    == content.nb_partitions,
                "Partitions indices should be contiguous" );
            geode::OpenGeodeIOModelException::test(
                std::distance( partitions.children( "DataSet" ).begin(),
                    partitions.children( "DataSet" ).end() )
                    == 1,
                "Each Partitions should hold one DataSet" );
            const auto file =
                ( std::filesystem::path{ geode::to_string( filename ) }
                        .parent_path()
                    / partitions.child( "DataSet" )
                        .attribute( "file" )
                        .value() )
                    .string();
            geode::OpenGeodeIOModelException::test(
                std::filesystem::exists( file ), "Referenced file ", file,
                " should exist" );
            content.nb_partitions++;
        }
        const auto data_assembly = content.collection.child( "DataAssembly" );
        geode::OpenGeodeIOModelException::test(
            std::string_view{ data_assembly.attribute( "encoding" ).value() }
                == "base64",
            "DataAssembly should be base64 encoded" );
        std::string decoded;
        geode::OpenGeodeIOModelException::test(
            absl::Base64Unescape(
                absl::StripLeadingAsciiWhitespace( data_assembly.text().get() ),
                &decoded ),
            "Cannot decode DataAssembly" );
        geode::OpenGeodeIOModelException::test(
            static_cast< bool >(
                content.assembly.load_string( decoded.c_str() ) ),
            "Cannot parse DataAssembly" );
    }

    geode::index_t nb_datasets( const pugi::xml_node& node )
    {
        return static_cast< geode::index_t >(
            std::distance( node.children( "dataset" ).begin(),
                node.children( "dataset" ).end() ) );
    }

    /// Node ids are 1..N in document (pre-order) order, datasets reference
    /// partitions
    void check_assembly_node( const pugi::xml_node& node,
        geode::index_t nb_partitions,
        geode::index_t& next_id )
    {
        for( const auto& child : node.children() )
        {
            if( std::string_view{ child.name() } == "dataset" )
            {
                geode::OpenGeodeIOModelException::test(
                    child.attribute( "id" ).as_uint() < nb_partitions,
                    "Dataset id should be a partition index" );
                continue;
            }
            const auto id = child.attribute( "id" ).as_uint();
            geode::OpenGeodeIOModelException::test( id == next_id,
                "Assembly node ", child.name(), " id should be ", next_id,
                " in document order, got ", id );
            next_id++;
            check_assembly_node( child, nb_partitions, next_id );
        }
    }

    template < typename Model, typename ItemsCounter >
    void check_model_boundaries( const pugi::xml_node& root,
        const Model& model,
        const ItemsCounter& nb_items )
    {
        const auto boundaries = root.child( "ModelBoundaries" );
        std::vector< geode::index_t > expected;
        for( const auto& boundary : model.model_boundaries() )
        {
            expected.push_back( nb_items( boundary ) );
        }
        std::vector< geode::index_t > written;
        for( const auto& boundary : boundaries.children() )
        {
            written.push_back( nb_datasets( boundary ) );
        }
        absl::c_sort( expected );
        absl::c_sort( written );
        geode::OpenGeodeIOModelException::test( expected == written,
            "ModelBoundaries should hold one node per model boundary with "
            "its items" );
    }

    template < typename Model >
    void check_assembly( const VTPCContent& content,
        const Model& model,
        geode::index_t nb_components )
    {
        geode::OpenGeodeIOModelException::test(
            content.nb_partitions == nb_components,
            "Wrong number of "
            "Partitions: ",
            content.nb_partitions, " instead of ", nb_components );
        const auto root = content.assembly.child( "assembly" );
        geode::OpenGeodeIOModelException::test(
            root.attribute( "id" ).as_uint() == 0
                && std::string_view{ root.attribute( "type" ).value() }
                       == "vtkDataAssembly",
            "Wrong assembly root" );
        const auto components = root.child( "Components" );
        geode::OpenGeodeIOModelException::test(
            nb_datasets( components.child( "Corners" ) ) == model.nb_corners()
                && nb_datasets( components.child( "Lines" ) )
                       == model.nb_lines(),
            "Components/Corners and Components/Lines should hold every "
            "corner and line" );
        if constexpr( Model::dim >= 2 )
        {
            geode::OpenGeodeIOModelException::test(
                nb_datasets( components.child( "Surfaces" ) )
                    == model.nb_surfaces(),
                "Components/Surfaces should hold every surface" );
        }
        geode::index_t next_id{ 1 };
        check_assembly_node( root, content.nb_partitions, next_id );
    }

    void test_brep()
    {
        const auto brep_filename =
            absl::StrCat( geode::DATA_PATH, "mss.og_brep" );
        const auto brep =
            geode::load_one( geode::load_brep( brep_filename ), brep_filename );
        const auto nb_components = brep.nb_corners() + brep.nb_lines()
                                   + brep.nb_surfaces() + brep.nb_blocks();
        check_files( geode::save_brep( brep, "vtpc_mss.vtpc" ), nb_components );
        VTPCContent content;
        load_vtpc( "vtpc_mss.vtpc", content );
        check_assembly( content, brep, nb_components );
        const auto root = content.assembly.child( "assembly" );
        geode::OpenGeodeIOModelException::test(
            nb_datasets( root.child( "Components" ).child( "Blocks" ) )
                == brep.nb_blocks(),
            "Components/Blocks should hold every block" );
        check_model_boundaries( root, brep, [&brep]( const auto& boundary ) {
            geode::index_t count{ 0 };
            for( [[maybe_unused]] const auto& item :
                brep.model_boundary_items( boundary ) )
            {
                count++;
            }
            return count;
        } );
    }

    void test_section()
    {
        const auto section_filename =
            absl::StrCat( geode::DATA_PATH, "mss_cut_section.og_sctn" );
        const auto section = geode::load_one(
            geode::load_section( section_filename ), section_filename );
        const auto nb_components =
            section.nb_corners() + section.nb_lines() + section.nb_surfaces();
        check_files(
            geode::save_section( section, "vtpc_mss_cut_section.vtpc" ),
            nb_components );
        VTPCContent content;
        load_vtpc( "vtpc_mss_cut_section.vtpc", content );
        check_assembly( content, section, nb_components );
        const auto root = content.assembly.child( "assembly" );
        geode::OpenGeodeIOModelException::test(
            !root.child( "Components" ).child( "Blocks" )
                && !root.child( "BlockCollections" ),
            "A Section should not have blocks" );
        check_model_boundaries(
            root, section, [&section]( const auto& boundary ) {
                geode::index_t count{ 0 };
                for( [[maybe_unused]] const auto& item :
                    section.model_boundary_items( boundary ) )
                {
                    count++;
                }
                return count;
            } );
    }

    void test_node_names()
    {
        const auto brep_filename =
            absl::StrCat( geode::DATA_PATH, "mss.og_brep" );
        auto brep =
            geode::load_one( geode::load_brep( brep_filename ), brep_filename );
        geode::BRepBuilder builder{ brep };
        const auto& boundary =
            brep.model_boundary( builder.add_model_boundary() );
        builder.set_model_boundary_name( boundary, "my boundary" );
        builder.add_surface_in_model_boundary(
            *brep.surfaces().begin(), boundary );
        const auto& collection =
            brep.corner_collection( builder.add_corner_collection() );
        builder.set_corner_collection_name( collection, "1st" );
        builder.add_corner_in_corner_collection(
            *brep.corners().begin(), collection );
        const auto& reserved =
            brep.surface_collection( builder.add_surface_collection() );
        builder.set_surface_collection_name( reserved, "dataset" );
        builder.add_surface_in_surface_collection(
            *brep.surfaces().begin(), reserved );
        for( const auto& line : brep.lines() )
        {
            const auto& same =
                brep.line_collection( builder.add_line_collection() );
            builder.set_line_collection_name( same, "same" );
            builder.add_line_in_line_collection( line, same );
            if( brep.nb_line_collections() == 2 )
            {
                break;
            }
        }
        [[maybe_unused]] const auto files =
            geode::save_brep( brep, "names.vtpc" );
        VTPCContent content;
        load_vtpc( "names.vtpc", content );
        const auto root = content.assembly.child( "assembly" );
        geode::OpenGeodeIOModelException::test(
            nb_datasets( root.child( "ModelBoundaries" ).child( "myboundary" ) )
                == 1,
            "Model boundary \"my boundary\" should be named myboundary" );
        geode::OpenGeodeIOModelException::test(
            nb_datasets( root.child( "CornerCollections" ).child( "_1st" ) )
                == 1,
            "Corner collection \"1st\" should be named _1st" );
        geode::OpenGeodeIOModelException::test(
            nb_datasets(
                root.child( "SurfaceCollections" ).child( "_dataset" ) )
                == 1,
            "Surface collection \"dataset\" should be named _dataset" );
        const auto line_collections = root.child( "LineCollections" );
        geode::OpenGeodeIOModelException::test(
            nb_datasets( line_collections.child( "same" ) ) == 1
                && nb_datasets( line_collections.child( "same_1" ) ) == 1,
            "Line collections both named \"same\" should be named same "
            "and same_1" );
        geode::index_t next_id{ 1 };
        check_assembly_node( root, content.nb_partitions, next_id );
    }

    void test_regular_grid()
    {
        geode::BRep brep;
        geode::BRepBuilder brep_builder{ brep };
        const auto& block = brep.block(
            brep_builder.add_block( geode::MeshFactory::default_impl(
                geode::RegularGrid3D::type_name_static() ) ) );
        brep_builder.block_mesh_builder< geode::RegularGrid3D >( block )
            ->initialize_grid( geode::Point3D{ { 0, 0, 0 } }, { 2, 2, 2 }, 1 );
        check_files( geode::save_brep( brep, "vtpc_grid_brep.vtpc" ), 1 );
        VTPCContent content;
        load_vtpc( "vtpc_grid_brep.vtpc", content );
        const std::string_view file{ content.collection.child( "Partitions" )
                .child( "DataSet" )
                .attribute( "file" )
                .value() };
        geode::OpenGeodeIOModelException::test( absl::EndsWith( file, ".vti" ),
            "A regular grid block should be written as a .vti partition" );
    }

    /// Parses the XML part of a written VTK file, the raw AppendedData is
    /// left out
    pugi::xml_node load_poly_data(
        pugi::xml_document& document, const std::string& filename )
    {
        std::ifstream file{ filename, std::ios::binary };
        std::string content{ std::istreambuf_iterator< char >{ file },
            std::istreambuf_iterator< char >{} };
        const auto appended = content.find( "<AppendedData" );
        if( appended != std::string::npos )
        {
            content.resize( appended );
            content.append( "</VTKFile>" );
        }
        geode::OpenGeodeIOModelException::test(
            static_cast< bool >(
                document.load_buffer( content.data(), content.size() ) ),
            "[TEST] ", filename, " should be a valid XML file" );
        return document.child( "VTKFile" ).child( "PolyData" );
    }

    void test_wire()
    {
        auto curve = geode::EdgedCurve3D::create();
        auto curve_builder = geode::EdgedCurveBuilder3D::create( *curve );
        curve_builder->create_point( geode::Point3D{ { 0, 0, 0 } } );
        curve_builder->create_point( geode::Point3D{ { 3, 0, 0 } } );
        curve_builder->create_point( geode::Point3D{ { 3, 4, 0 } } );
        curve_builder->create_edge( 0, 1 );
        curve_builder->create_edge( 1, 2 );
        const std::array< geode::index_t, 1 > corner_vertices{ 1 };
        auto wire = geode::convert_curve_into_wire( *curve, corner_vertices );
        geode::WireBuilder builder{ wire };
        const auto& collection =
            wire.line_collection( builder.add_line_collection() );
        builder.set_line_collection_name( collection, "upper" );
        builder.add_line_in_line_collection(
            *wire.lines().begin(), collection );
        const auto nb_components = wire.nb_corners() + wire.nb_lines();
        check_files(
            geode::save_wire( wire, "vtpc_wire.vtpc" ), nb_components );
        VTPCContent content;
        load_vtpc( "vtpc_wire.vtpc", content );
        check_assembly( content, wire, nb_components );
        const auto root = content.assembly.child( "assembly" );
        const auto components = root.child( "Components" );
        geode::OpenGeodeIOModelException::test(
            !components.child( "Surfaces" ) && !components.child( "Blocks" )
                && !root.child( "SurfaceCollections" )
                && !root.child( "BlockCollections" ),
            "A Wire should only have corners and lines" );
        geode::OpenGeodeIOModelException::test(
            nb_datasets( root.child( "LineCollections" ).child( "upper" ) )
                == 1,
            "Line collection upper should hold its line" );
        check_model_boundaries( root, wire, [&wire]( const auto& boundary ) {
            geode::index_t count{ 0 };
            for( [[maybe_unused]] const auto& item :
                wire.model_boundary_items( boundary ) )
            {
                count++;
            }
            return count;
        } );
        const auto crs_array = geode::detail::crs_array_name(
            3, geode::COMPONENT_MESH_3D_CRS_NAME );
        for( const auto& partitions :
            content.collection.children( "Partitions" ) )
        {
            const auto file =
                partitions.child( "DataSet" ).attribute( "file" ).as_string();
            pugi::xml_document document;
            const auto poly_data = load_poly_data( document, file );
            geode::OpenGeodeIOModelException::test(
                static_cast< bool >( poly_data.child( "Piece" )
                        .child( "PointData" )
                        .find_child_by_attribute(
                            "DataArray", "Name", crs_array.c_str() ) ),
                "[TEST] ", file, " should have the ", crs_array, " array" );
            geode::OpenGeodeIOModelException::test(
                geode::detail::read_ascii_string_array(
                    poly_data.child( "FieldData" )
                        .find_child_by_attribute( "DataArray", "Name",
                            geode::to_string( geode::detail::CRS_FIELD_DATA )
                                .c_str() ) )
                    == std::vector< std::string >{ crs_array },
                "[TEST] ", file, " should list ", crs_array,
                " in its FieldData" );
        }
    }

    /// A Wire with only its native coordinates is still written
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
        check_files( geode::save_wire( wire, "vtpc_wire_no_crs.vtpc" ), 2 );
        VTPCContent content;
        load_vtpc( "vtpc_wire_no_crs.vtpc", content );
        check_assembly( content, wire, 2 );
    }
} // namespace

int main()
{
    try
    {
        geode::OpenGeodeIOMeshLibrary::initialize();
        geode::OpenGeodeIOModelLibrary::initialize();

        test_brep();
        test_section();
        test_node_names();
        test_regular_grid();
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
