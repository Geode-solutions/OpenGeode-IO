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

#include <fstream>
#include <iterator>

#include <geode/tests_config.hpp>

#include <filesystem>

#include <absl/algorithm/container.h>
#include <absl/strings/ascii.h>
#include <absl/strings/match.h>
#include <absl/strings/str_join.h>

#include <geode/basic/assert.hpp>
#include <geode/basic/attribute_manager.hpp>
#include <geode/basic/logger.hpp>
#include <geode/basic/variable_attribute.hpp>

#include <geode/geometry/point.hpp>

#include <geode/image/core/raster_image.hpp>

#include <geode/mesh/builder/coordinate_reference_system_manager_builder.hpp>
#include <geode/mesh/builder/coordinate_reference_system_managers_builder.hpp>
#include <geode/mesh/builder/edged_curve_builder.hpp>
#include <geode/mesh/builder/point_set_builder.hpp>
#include <geode/mesh/builder/polygonal_surface_builder.hpp>
#include <geode/mesh/builder/triangulated_surface_builder.hpp>
#include <geode/mesh/core/attribute_coordinate_reference_system.hpp>
#include <geode/mesh/core/coordinate_reference_system_manager.hpp>
#include <geode/mesh/core/edged_curve.hpp>
#include <geode/mesh/core/point_set.hpp>
#include <geode/mesh/core/polygonal_surface.hpp>
#include <geode/mesh/core/texture2d.hpp>
#include <geode/mesh/core/texture_manager.hpp>
#include <geode/mesh/core/triangulated_surface.hpp>
#include <geode/mesh/io/edged_curve_output.hpp>
#include <geode/mesh/io/point_set_output.hpp>
#include <geode/mesh/io/polygonal_surface_input.hpp>
#include <geode/mesh/io/polygonal_surface_output.hpp>
#include <geode/mesh/io/triangulated_surface_output.hpp>

#include <geode/io/mesh/common.hpp>
#include <geode/io/mesh/detail/vtk_crs.hpp>

void check( const geode::PolygonalSurface3D& surface,
    const std::array< geode::index_t, 2 >& test_answers,
    absl::Span< const geode::uuid > vertex_attributes,
    absl::Span< const geode::uuid > polygon_attributes )
{
    geode::OpenGeodeIOMeshException::test(
        surface.nb_vertices() == test_answers[0],
        "Number of vertices in the loaded Surface is not correct: "
        "should be ",
        test_answers[0], ", get ", surface.nb_vertices() );
    geode::OpenGeodeIOMeshException::test(
        surface.nb_polygons() == test_answers[1],
        "Number of polygons in the loaded Surface is not correct: "
        "should be ",
        test_answers[1], ", get ", surface.nb_polygons() );
    for( const auto& id : vertex_attributes )
    {
        geode::OpenGeodeIOMeshException::test(
            surface.vertex_attribute_manager().attribute_exists( id ),
            "Attribute ", id.string(),
            " was not be loaded as attribute on vertices" );
    }
    for( const auto& id : polygon_attributes )
    {
        geode::OpenGeodeIOMeshException::test(
            surface.polygon_attribute_manager().attribute_exists( id ),
            "Attribute ", id.string(),
            " was not be loaded as attribute on polygons" );
    }
}

void run_test( std::string_view filename,
    const std::array< geode::index_t, 2 >& test_answers,
    absl::Span< const geode::uuid > vertex_attributes,
    absl::Span< const geode::uuid > polygon_attributes )
{
    // Load file
    const auto surface_filename = absl::StrCat( geode::DATA_PATH, filename );
    auto surface =
        geode::load_one( geode::load_polygonal_surface< 3 >( surface_filename ),
            surface_filename );
    check( *surface, test_answers, vertex_attributes, polygon_attributes );

    // Save file
    std::string_view filename_without_ext{ filename };
    filename_without_ext.remove_suffix( 4 );
    const auto output_filename_default =
        absl::StrCat( filename_without_ext, ".", surface->native_extension() );
    geode::save_polygonal_surface( *surface, output_filename_default );

    // Reload file
    auto reload_surface = geode::load_one(
        geode::load_polygonal_surface< 3 >( output_filename_default ),
        output_filename_default );
    check(
        *reload_surface, test_answers, vertex_attributes, polygon_attributes );

    // Save file
    const auto output_filename_vtp =
        absl::StrCat( filename_without_ext, "_output.vtp" );
    geode::save_polygonal_surface( *surface, output_filename_vtp );

    // Reload file
    auto reload_surface_vtp = geode::load_one(
        geode::load_polygonal_surface< 3 >( output_filename_vtp ),
        output_filename_vtp );
    check( *reload_surface_vtp, test_answers, vertex_attributes,
        polygon_attributes );
}

void check_same_attributes( const geode::AttributeManager& reference,
    const geode::AttributeManager& manager,
    std::string_view filename )
{
    for( const auto& reference_id : reference.attribute_ids() )
    {
        const auto reference_attribute =
            reference.find_generic_attribute( reference_id );
        const auto name = reference_attribute->name().value();
        const auto ids = manager.attribute_ids_matching_name( name );
        geode::OpenGeodeIOMeshException::test( ids && ids->size() == 1,
            "Attribute ", name, " was not loaded from ", filename );
        const auto attribute = manager.find_generic_attribute( ids->at( 0 ) );
        geode::OpenGeodeIOMeshException::test(
            attribute->nb_items() == reference_attribute->nb_items(),
            "Wrong number of items for attribute ", name, " in ", filename );
        for( const auto e : geode::Range{ reference.nb_elements() } )
        {
            for( const auto i : geode::LRange{ attribute->nb_items() } )
            {
                const auto expected =
                    reference_attribute->generic_item_value( e, i );
                const auto value = attribute->generic_item_value( e, i );
                geode::OpenGeodeIOMeshException::test(
                    std::fabs( value - expected )
                        <= 1e-6 * std::max( 1.f, std::fabs( expected ) ),
                    "Wrong value for attribute ", name, " on element ", e,
                    " in ", filename, ": should be ", expected, ", get ",
                    value );
            }
        }
    }
}

void check_same_surface( const geode::PolygonalSurface3D& reference,
    const geode::PolygonalSurface3D& surface,
    std::string_view filename )
{
    check(
        surface, { reference.nb_vertices(), reference.nb_polygons() }, {}, {} );
    for( const auto v : geode::Range{ reference.nb_vertices() } )
    {
        geode::OpenGeodeIOMeshException::test(
            surface.point( v ).inexact_equal( reference.point( v ) ),
            "Wrong point ", v, " in ", filename );
    }
    for( const auto p : geode::Range{ reference.nb_polygons() } )
    {
        geode::OpenGeodeIOMeshException::test(
            surface.polygon_vertices( p ) == reference.polygon_vertices( p ),
            "Wrong polygon ", p, " in ", filename );
    }
    check_same_attributes( reference.vertex_attribute_manager(),
        surface.vertex_attribute_manager(), filename );
    check_same_attributes( reference.polygon_attribute_manager(),
        surface.polygon_attribute_manager(), filename );
}

void run_encoding_test(
    const geode::PolygonalSurface3D& reference, std::string_view filename )
{
    const auto surface_filename = absl::StrCat( geode::DATA_PATH, filename );
    const auto surface =
        geode::load_one( geode::load_polygonal_surface< 3 >( surface_filename ),
            surface_filename );
    check_same_surface( reference, *surface, filename );

    const auto output_filename = absl::StrCat( "output_", filename );
    geode::save_polygonal_surface( *surface, output_filename );
    const auto reload_surface =
        geode::load_one( geode::load_polygonal_surface< 3 >( output_filename ),
            output_filename );
    check_same_surface( reference, *reload_surface, output_filename );
}

void run_encoding_tests()
{
    const auto reference_filename =
        absl::StrCat( geode::DATA_PATH, "dfn1_ascii.vtp" );
    const auto reference = geode::load_one(
        geode::load_polygonal_surface< 3 >( reference_filename ),
        reference_filename );
    for( const auto encoding : { "raw", "raw_compressed", "base64",
             "base64_compressed", "binary", "binary_compressed" } )
    {
        run_encoding_test(
            *reference, absl::StrCat( "dfn1_mixed_types_", encoding, ".vtp" ) );
    }
}

template < typename T >
std::shared_ptr< geode::VariableAttribute< T > > create_attribute(
    geode::AttributeManager& manager, std::string_view name, T no_value )
{
    geode::AttributeValues< T > values;
    values.default_value = no_value;
    values.no_value = no_value;
    geode::AttributeProperties properties;
    properties.transferable = true;
    const auto id = manager.create_attribute< geode::VariableAttribute, T >(
        name, values, properties );
    return manager.find_attribute< geode::VariableAttribute, T >( id );
}

void run_attribute_types_test()
{
    const auto surface_filename =
        absl::StrCat( geode::DATA_PATH, "dfn1_ascii.vtp" );
    auto surface =
        geode::load_one( geode::load_polygonal_surface< 3 >( surface_filename ),
            surface_filename );
    auto precise = create_attribute< double >(
        surface->vertex_attribute_manager(), "precise", std::nan( "" ) );
    for( const auto v : geode::Range{ surface->nb_vertices() } )
    {
        precise->set_value( v, 1. + v * 1e-12 );
    }
    auto negative =
        create_attribute< int >( surface->polygon_attribute_manager(),
            "negative", std::numeric_limits< int >::max() );
    for( const auto p : geode::Range{ surface->nb_polygons() } )
    {
        negative->set_value( p, -static_cast< int >( p ) );
    }
    auto optional_id = create_attribute< geode::index_t >(
        surface->polygon_attribute_manager(), "optional_id", geode::NO_ID );
    for( const auto p : geode::Range{ surface->nb_polygons() } )
    {
        if( p % 2 == 0 )
        {
            optional_id->set_value( p, p );
        }
    }
    geode::save_polygonal_surface( *surface, "attribute_types.vtp" );

    const auto reload = geode::load_one(
        geode::load_polygonal_surface< 3 >( "attribute_types.vtp" ),
        "attribute_types.vtp" );
    const auto& vertex_manager = reload->vertex_attribute_manager();
    const auto reload_precise =
        vertex_manager.find_read_only_attribute< double >(
            vertex_manager.attribute_ids_matching_name( "precise" )->at( 0 ) );
    for( const auto v : geode::Range{ surface->nb_vertices() } )
    {
        geode::OpenGeodeIOMeshException::test(
            reload_precise->value( v ) == precise->value( v ),
            "Double attribute value was not saved exactly" );
    }
    const auto& polygon_manager = reload->polygon_attribute_manager();
    const auto reload_negative = polygon_manager.find_generic_attribute(
        polygon_manager.attribute_ids_matching_name( "negative" )->at( 0 ) );
    for( const auto p : geode::Range{ surface->nb_polygons() } )
    {
        geode::OpenGeodeIOMeshException::test(
            reload_negative->generic_value( p ) == -static_cast< float >( p ),
            "Negative int attribute value was not saved correctly" );
    }
    const auto reload_optional_id = polygon_manager.find_generic_attribute(
        polygon_manager.attribute_ids_matching_name( "optional_id" )->at( 0 ) );
    for( const auto p : geode::Range{ surface->nb_polygons() } )
    {
        if( p % 2 == 0 )
        {
            geode::OpenGeodeIOMeshException::test(
                reload_optional_id->has_value( p )
                    && reload_optional_id->generic_value( p )
                           == static_cast< float >( p ),
                "Set index attribute value was not saved correctly" );
        }
        else
        {
            geode::OpenGeodeIOMeshException::test(
                !reload_optional_id->has_value( p ),
                "Index attribute without value was not saved as no value" );
        }
    }
}

void test_array_attributes()
{
    const auto surface_filename =
        absl::StrCat( geode::DATA_PATH, "dfn1_ascii.vtp" );
    auto surface =
        geode::load_one( geode::load_polygonal_surface< 3 >( surface_filename ),
            surface_filename );
    auto& manager = surface->polygon_attribute_manager();
    std::array< double, 6 > no_tensor;
    no_tensor.fill( std::nan( "" ) );
    auto tensor = create_attribute< std::array< double, 6 > >(
        manager, "tensor", no_tensor );
    std::array< geode::index_t, 8 > no_ids;
    no_ids.fill( geode::NO_ID );
    auto ids = create_attribute< std::array< geode::index_t, 8 > >(
        manager, "ids", no_ids );
    for( const auto p : geode::Range{ surface->nb_polygons() } )
    {
        std::array< double, 6 > tensor_value;
        for( const auto i : geode::LIndices{ tensor_value } )
        {
            tensor_value[i] = 1. + ( 6 * p + i ) * 1e-12;
        }
        tensor->set_value( p, tensor_value );
        std::array< geode::index_t, 8 > ids_value;
        for( const auto i : geode::LIndices{ ids_value } )
        {
            ids_value[i] = ( 1U << 24 ) + 8 * p + i + 1;
        }
        ids->set_value( p, ids_value );
    }
    geode::save_polygonal_surface( *surface, "array_attributes.vtp" );

    const auto reload = geode::load_one(
        geode::load_polygonal_surface< 3 >( "array_attributes.vtp" ),
        "array_attributes.vtp" );
    const auto& reload_manager = reload->polygon_attribute_manager();
    const auto reload_tensor =
        reload_manager.find_read_only_attribute< std::vector< double > >(
            reload_manager.attribute_ids_matching_name( "tensor" )->at( 0 ) );
    const auto reload_ids =
        reload_manager
            .find_read_only_attribute< std::vector< geode::index_t > >(
                reload_manager.attribute_ids_matching_name( "ids" )->at( 0 ) );
    for( const auto p : geode::Range{ surface->nb_polygons() } )
    {
        const auto& tensor_value = tensor->value( p );
        geode::OpenGeodeIOMeshException::test(
            reload_tensor->value( p )
                == std::vector< double >(
                    tensor_value.begin(), tensor_value.end() ),
            "[TEST] std::array< double, 6 > attribute was not saved exactly" );
        const auto& ids_value = ids->value( p );
        geode::OpenGeodeIOMeshException::test(
            reload_ids->value( p )
                == std::vector< geode::index_t >(
                    ids_value.begin(), ids_value.end() ),
            "[TEST] std::array< index_t, 8 > attribute was not saved "
            "exactly" );
    }
}

double temperature_value( double time, geode::index_t vertex )
{
    return 10. * time + vertex;
}

void test_time_series()
{
    auto surface = geode::PolygonalSurface3D::create();
    auto builder = geode::PolygonalSurfaceBuilder3D::create( *surface );
    builder->create_point( geode::Point3D{ { 0, 0, 0 } } );
    builder->create_point( geode::Point3D{ { 1, 0, 0 } } );
    builder->create_point( geode::Point3D{ { 0, 1, 0 } } );
    builder->create_point( geode::Point3D{ { 1, 1, 1 } } );
    builder->create_polygon( { 0, 1, 2 } );
    builder->create_polygon( { 1, 3, 2 } );
    const std::array< double, 3 > creation_times{ 2., 0.5, 1. };
    auto& manager = surface->vertex_attribute_manager();
    for( const auto time : creation_times )
    {
        const auto step =
            manager.find_attribute< geode::VariableAttribute, double >(
                manager.create_time_step_attribute< geode::VariableAttribute,
                    double >( "temperature", time, { 0, 0 }, {} ) );
        for( const auto vertex : geode::Range{ surface->nb_vertices() } )
        {
            step->set_value( vertex, temperature_value( time, vertex ) );
        }
    }
    const std::array< double, 2 > same_name_values{ 1., 2. };
    auto& polygon_manager = surface->polygon_attribute_manager();
    for( const auto value : same_name_values )
    {
        const auto id =
            polygon_manager
                .create_attribute< geode::VariableAttribute, double >(
                    "temperature", { value, 0 }, {} );
    }
    geode::save_polygonal_surface( *surface, "time_series.vtp" );
    const auto reload_surface = geode::load_one(
        geode::load_polygonal_surface< 3 >( "time_series.vtp" ),
        "time_series.vtp" );
    const auto& reload_manager = reload_surface->vertex_attribute_manager();
    const std::array< double, 3 > sorted_times{ 0.5, 1., 2. };
    for( const auto step : geode::Indices{ sorted_times } )
    {
        const auto name = absl::StrCat( "temperature@", step );
        const auto ids = reload_manager.attribute_ids_matching_name( name );
        geode::OpenGeodeIOMeshException::test(
            ids && ids->size() == 1, "Attribute ", name, " should be written" );
        const auto attribute =
            reload_manager.find_read_only_attribute< double >( ids->front() );
        for( const auto vertex : geode::Range{ reload_surface->nb_vertices() } )
        {
            geode::OpenGeodeIOMeshException::test(
                attribute->value( vertex )
                    == temperature_value( sorted_times[step], vertex ),
                "Wrong value of ", name, " at vertex ", vertex );
        }
    }
    const auto& reload_polygon_manager =
        reload_surface->polygon_attribute_manager();
    for( const auto index : geode::Indices{ same_name_values } )
    {
        const auto name = absl::StrCat( "temperature_", index );
        const auto ids =
            reload_polygon_manager.attribute_ids_matching_name( name );
        const auto attribute =
            reload_polygon_manager.find_read_only_attribute< double >(
                ids->front() );
        for( const auto polygon :
            geode::Range{ reload_surface->nb_polygons() } )
        {
            geode::OpenGeodeIOMeshException::test(
                attribute->value( polygon ) == same_name_values[index],
                "Wrong value of ", name, " at polygon ", polygon );
        }
    }
}

void test_duplicated_names()
{
    auto surface = geode::PolygonalSurface3D::create();
    auto builder = geode::PolygonalSurfaceBuilder3D::create( *surface );
    builder->create_point( geode::Point3D{ { 0, 0, 0 } } );
    builder->create_point( geode::Point3D{ { 1, 0, 0 } } );
    builder->create_point( geode::Point3D{ { 0, 1, 0 } } );
    builder->create_polygon( { 0, 1, 2 } );
    auto& manager = surface->polygon_attribute_manager();
    for( const auto value : { 1., 2. } )
    {
        [[maybe_unused]] const auto id =
            manager.create_attribute< geode::VariableAttribute, double >(
                "value", { value, 0 }, {} );
    }
    [[maybe_unused]] const auto literal_id =
        manager.create_attribute< geode::VariableAttribute, double >(
            "value_0", { 3., 0 }, {} );
    geode::save_polygonal_surface( *surface, "duplicated_names.vtp" );
    const auto reload = geode::load_one(
        geode::load_polygonal_surface< 3 >( "duplicated_names.vtp" ),
        "duplicated_names.vtp" );
    const auto& reload_manager = reload->polygon_attribute_manager();
    const auto literal = reload_manager.find_read_only_attribute< double >(
        reload_manager.attribute_ids_matching_name( "value_0" )->front() );
    geode::OpenGeodeIOMeshException::test( literal->value( 0 ) == 3.,
        "[TEST] Attribute value_0 should keep its name" );
    std::vector< double > renamed_values;
    for( const auto& id : reload_manager.attribute_ids() )
    {
        const auto attribute = reload_manager.find_generic_attribute( id );
        const auto name = attribute->name().value();
        if( name != "value_0" && absl::StartsWith( name, "value_" ) )
        {
            renamed_values.push_back( attribute->generic_value( 0 ) );
        }
    }
    absl::c_sort( renamed_values );
    geode::OpenGeodeIOMeshException::test(
        renamed_values == std::vector< double >{ 1., 2. },
        "[TEST] Attributes with the same name should get unique names" );
}

void test_texture_files()
{
    auto surface = geode::PolygonalSurface3D::create();
    auto builder = geode::PolygonalSurfaceBuilder3D::create( *surface );
    builder->create_point( geode::Point3D{ { 0, 0, 0 } } );
    builder->create_point( geode::Point3D{ { 1, 0, 0 } } );
    builder->create_point( geode::Point3D{ { 0, 1, 0 } } );
    builder->create_polygon( { 0, 1, 2 } );
    auto& texture =
        surface->texture_manager().find_or_create_texture( "dir/texture" );
    texture.set_image( geode::RasterImage2D{ { 2, 2 } } );
    for( const auto v : geode::LRange{ 3 } )
    {
        texture.set_texture_coordinates(
            { 0, v }, geode::Point2D{ { 0.5 * v, 0.25 * v } } );
    }
    const auto files =
        geode::save_polygonal_surface( *surface, "textured.vtp" );
    geode::OpenGeodeIOMeshException::test( files.size() == 2,
        "[TEST] Texture image file should be returned, got ", files.size(),
        " files" );
    geode::OpenGeodeIOMeshException::test(
        files[1] == "textured_dir_texture.vti",
        "[TEST] Wrong texture image file: ", files[1] );
    geode::OpenGeodeIOMeshException::test( std::filesystem::exists( files[1] ),
        "[TEST] Texture image file should exist" );
}

void test_texture_split_vertices()
{
    auto surface = geode::PolygonalSurface3D::create();
    auto builder = geode::PolygonalSurfaceBuilder3D::create( *surface );
    builder->create_point( geode::Point3D{ { 0, 0, 0 } } );
    builder->create_point( geode::Point3D{ { 1, 0, 0 } } );
    builder->create_point( geode::Point3D{ { 1, 1, 0 } } );
    builder->create_point( geode::Point3D{ { 0, 1, 0 } } );
    // Vertex 1 is used twice by the first polygon
    builder->create_polygon( { 0, 1, 2, 1 } );
    builder->create_polygon( { 0, 2, 3 } );
    auto& texture = surface->texture_manager().find_or_create_texture( "uv" );
    const std::array< std::vector< geode::Point2D >, 2 > uvs{ {
        { geode::Point2D{ { 0, 0 } }, geode::Point2D{ { 1, 0 } },
            geode::Point2D{ { 1, 1 } }, geode::Point2D{ { 0.5, 0.5 } } },
        { geode::Point2D{ { 0, 0 } }, geode::Point2D{ { 0.2, 1 } },
            geode::Point2D{ { 0, 1 } } },
    } };
    for( const auto p : geode::LIndices{ uvs } )
    {
        for( const auto v : geode::LIndices{ uvs[p] } )
        {
            texture.set_texture_coordinates( { p, v }, uvs[p][v] );
        }
    }
    geode::save_polygonal_surface( *surface, "texture_split.vtp" );

    const auto reload = geode::load_one(
        geode::load_polygonal_surface< 3 >( "texture_split.vtp" ),
        "texture_split.vtp" );
    // Vertex 0 is shared with the same UV, vertex 1 has 2 UVs, vertex 2 has
    // 2 UVs: 6 vertices
    geode::OpenGeodeIOMeshException::test( reload->nb_vertices() == 6,
        "[TEST] Wrong number of split vertices: ", reload->nb_vertices() );
    const auto& manager = reload->vertex_attribute_manager();
    const auto reload_uv =
        manager.find_read_only_attribute< std::array< double, 2 > >(
            manager.attribute_ids_matching_name( "uv" )->at( 0 ) );
    for( const auto p : geode::LIndices{ uvs } )
    {
        for( const auto v : geode::LIndices{ uvs[p] } )
        {
            const geode::PolygonVertex pv{ p, v };
            const auto vertex = reload->polygon_vertex( pv );
            geode::OpenGeodeIOMeshException::test(
                reload->point( vertex )
                    == surface->point( surface->polygon_vertex( pv ) ),
                "[TEST] Wrong point for polygon ", p, " corner ", v );
            const auto& uv = reload_uv->value( vertex );
            geode::OpenGeodeIOMeshException::test(
                uv[0] == uvs[p][v].value( 0 ) && uv[1] == uvs[p][v].value( 1 ),
                "[TEST] Wrong texture coordinates for polygon ", p, " corner ",
                v );
        }
    }
}

bool save_throws(
    const geode::PolygonalSurface3D& surface, std::string_view filename )
{
    try
    {
        geode::save_polygonal_surface( surface, filename );
    }
    catch( const geode::OpenGeodeException& )
    {
        return true;
    }
    return false;
}

void test_write_errors()
{
    const auto surface_filename =
        absl::StrCat( geode::DATA_PATH, "dfn1_ascii.vtp" );
    const auto surface =
        geode::load_one( geode::load_polygonal_surface< 3 >( surface_filename ),
            surface_filename );
    // A directory cannot be opened as an output file
    std::filesystem::create_directories( "directory.vtp" );
    geode::OpenGeodeIOMeshException::test(
        save_throws( *surface, "directory.vtp" ),
        "[TEST] Saving into a directory should throw" );
#ifdef __linux__
    // Writing into /dev/full always fails with ENOSPC
    std::filesystem::remove( "full.vtp" );
    std::filesystem::create_symlink( "/dev/full", "full.vtp" );
    geode::OpenGeodeIOMeshException::test( save_throws( *surface, "full.vtp" ),
        "[TEST] Saving into a full device should throw" );
#endif
}

void write_file( std::string_view filename, std::string_view content )
{
    std::ofstream file{ geode::to_string( filename ), std::ios::binary };
    file << content;
}

std::string vtp_file( std::string_view header_attributes,
    std::string_view piece_attributes,
    std::string_view piece_content )
{
    return absl::StrCat( "<?xml version=\"1.0\"?>\n<VTKFile type=\"PolyData\" "
                         "version=\"1.0\" byte_order=\"LittleEndian\" ",
        header_attributes, ">\n<PolyData>\n<Piece ", piece_attributes, ">\n",
        piece_content, "</Piece>\n</PolyData>\n</VTKFile>\n" );
}

std::string_view ascii_points()
{
    return "<Points><DataArray type=\"Float64\" NumberOfComponents=\"3\" "
           "format=\"ascii\">0 0 0 1 0 0 0 1 0 1 1 0</DataArray></Points>\n";
}

void check_load_fails( std::string_view filename, std::string_view content )
{
    write_file( filename, content );
    try
    {
        geode::Logger::info( "[TEST] Loading malformed file ", filename );
        geode::load_polygonal_surface< 3 >( filename );
    }
    catch( const geode::OpenGeodeException& )
    {
        return;
    }
    geode::OpenGeodeIOMeshException::test(
        false, "Loading malformed file ", filename, " should fail" );
}

void test_zlib_header_overflow()
{
    // Compressed header with 2 blocks of 2^31 bytes: total size overflows
    // a 32-bit integer
    const auto content = vtp_file(
        "header_type=\"UInt32\" compressor=\"vtkZLibDataCompressor\"",
        "NumberOfPoints=\"3\" NumberOfPolys=\"1\"",
        "<Points><DataArray type=\"Float32\" NumberOfComponents=\"3\" "
        "format=\"binary\">AgAAAAAAAIAAAACAGgAAABoAAAA="
        "eJztwQENAAAAwqD3T20PBxQAAADwbhAAAAF4nO3BAQ0AAADCoPdPbQ8HFAAAAPBuEAAA"
        "AQ==</DataArray></Points>\n"
        "<Polys><DataArray type=\"Int64\" Name=\"connectivity\" "
        "format=\"ascii\">0 1 2</DataArray>\n<DataArray type=\"Int64\" "
        "Name=\"offsets\" format=\"ascii\">3</DataArray></Polys>\n" );
    check_load_fails( "zlib_header_overflow.vtp", content );
}

std::string ascii_polys(
    std::string_view connectivity, std::string_view offsets )
{
    return absl::StrCat( "<Polys><DataArray type=\"Int64\" "
                         "Name=\"connectivity\" format=\"ascii\">",
        connectivity,
        "</DataArray>\n<DataArray type=\"Int64\" Name=\"offsets\" "
        "format=\"ascii\">",
        offsets, "</DataArray></Polys>\n" );
}

void test_wrong_number_of_offsets()
{
    check_load_fails( "wrong_number_of_offsets.vtp",
        vtp_file( "", "NumberOfPoints=\"4\" NumberOfPolys=\"2\"",
            absl::StrCat( ascii_points(), ascii_polys( "0 1 2", "3" ) ) ) );
}

void test_invalid_offsets()
{
    check_load_fails( "offsets_out_of_range.vtp",
        vtp_file( "", "NumberOfPoints=\"4\" NumberOfPolys=\"2\"",
            absl::StrCat(
                ascii_points(), ascii_polys( "0 1 2", "3 100000" ) ) ) );
    check_load_fails( "offsets_decreasing.vtp",
        vtp_file( "", "NumberOfPoints=\"4\" NumberOfPolys=\"2\"",
            absl::StrCat(
                ascii_points(), ascii_polys( "0 1 2 1 3 2", "3 2" ) ) ) );
}

std::unique_ptr< geode::PolygonalSurface3D > load_file(
    std::string_view filename, std::string_view content )
{
    write_file( filename, content );
    return geode::load_one(
        geode::load_polygonal_surface< 3 >( filename ), filename );
}

bool has_attribute(
    const geode::AttributeManager& manager, std::string_view name )
{
    const auto ids = manager.attribute_ids_matching_name( name );
    return ids && !ids->empty();
}

void test_zero_components()
{
    const auto surface = load_file( "zero_components.vtp",
        vtp_file( "", "NumberOfPoints=\"4\" NumberOfPolys=\"1\"",
            absl::StrCat( ascii_points(), ascii_polys( "0 1 2", "3" ),
                "<PointData><DataArray type=\"Float64\" Name=\"zero\" "
                "NumberOfComponents=\"0\" format=\"ascii\">1 2 3 "
                "4</DataArray><DataArray type=\"Float64\" Name=\"valid\" "
                "format=\"ascii\">1 2 3 4</DataArray></PointData>\n" ) ) );
    geode::OpenGeodeIOMeshException::test( surface->nb_polygons() == 1,
        "Surface with zero component array should be loaded" );
    geode::OpenGeodeIOMeshException::test(
        !has_attribute( surface->vertex_attribute_manager(), "zero" ),
        "Array with zero component should be skipped" );
    geode::OpenGeodeIOMeshException::test(
        has_attribute( surface->vertex_attribute_manager(), "valid" ),
        "Valid array should be loaded" );
}

void test_unsupported_array_type()
{
    const auto surface = load_file( "unsupported_array_type.vtp",
        vtp_file( "", "NumberOfPoints=\"4\" NumberOfPolys=\"1\"",
            absl::StrCat( ascii_points(), ascii_polys( "0 1 2", "3" ),
                "<CellData><DataArray type=\"String\" Name=\"names\" "
                "format=\"ascii\">97 0</DataArray><DataArray "
                "type=\"Int32\" Name=\"valid\" format=\"ascii\">"
                "1</DataArray></CellData>\n" ) ) );
    geode::OpenGeodeIOMeshException::test( surface->nb_polygons() == 1,
        "Surface with String array should be loaded" );
    geode::OpenGeodeIOMeshException::test(
        !has_attribute( surface->polygon_attribute_manager(), "names" ),
        "String array should be skipped" );
    geode::OpenGeodeIOMeshException::test(
        has_attribute( surface->polygon_attribute_manager(), "valid" ),
        "Valid array should be loaded" );
}

void test_appended_offset_out_of_range()
{
    const auto appended_data =
        "<AppendedData encoding=\"base64\">_CAAAAAAAAAAAAPA/</AppendedData>\n";
    const auto surface = load_file( "appended_offset_out_of_range.vtp",
        absl::StrCat( "<?xml version=\"1.0\"?>\n<VTKFile type=\"PolyData\" "
                      "version=\"1.0\" byte_order=\"LittleEndian\" "
                      "header_type=\"UInt32\">\n<PolyData>\n<Piece "
                      "NumberOfPoints=\"4\" NumberOfPolys=\"1\">\n",
            ascii_points(), ascii_polys( "0 1 2", "3" ),
            "<CellData><DataArray type=\"Float64\" Name=\"valid\" "
            "format=\"appended\" offset=\"0\"/><DataArray "
            "type=\"Float64\" Name=\"invalid\" format=\"appended\" "
            "offset=\"99999\"/></CellData>\n</Piece>\n</PolyData>\n",
            appended_data, "</VTKFile>\n" ) );
    geode::OpenGeodeIOMeshException::test(
        !has_attribute( surface->polygon_attribute_manager(), "invalid" ),
        "Array with invalid appended offset should be skipped" );
    geode::OpenGeodeIOMeshException::test(
        has_attribute( surface->polygon_attribute_manager(), "valid" ),
        "Valid appended array should be loaded" );
    check_load_fails( "appended_points_offset_out_of_range.vtp",
        absl::StrCat( "<?xml version=\"1.0\"?>\n<VTKFile type=\"PolyData\" "
                      "version=\"1.0\" byte_order=\"LittleEndian\" "
                      "header_type=\"UInt32\">\n<PolyData>\n<Piece "
                      "NumberOfPoints=\"4\" NumberOfPolys=\"1\">\n",
            "<Points><DataArray type=\"Float64\" NumberOfComponents=\"3\" "
            "format=\"appended\" offset=\"99999\"/></Points>\n",
            ascii_polys( "0 1 2", "3" ), "</Piece>\n</PolyData>\n",
            appended_data, "</VTKFile>\n" ) );
}

void test_empty_polygon()
{
    const auto surface = load_file( "empty_polygon.vtp",
        vtp_file( "", "NumberOfPoints=\"4\" NumberOfPolys=\"4\"",
            absl::StrCat( ascii_points(),
                ascii_polys( "0 1 2 1 3 1 3 2", "3 3 5 8" ),
                "<CellData><DataArray type=\"Int32\" Name=\"id\" "
                "format=\"ascii\">10 20 30 40</DataArray></CellData>\n" ) ) );
    geode::OpenGeodeIOMeshException::test( surface->nb_polygons() == 2,
        "Empty and degenerated polygons should be skipped" );
    const auto& manager = surface->polygon_attribute_manager();
    const auto attribute = manager.find_generic_attribute(
        manager.attribute_ids_matching_name( "id" )->at( 0 ) );
    geode::OpenGeodeIOMeshException::test(
        attribute->generic_value( 0 ) == 10.f
            && attribute->generic_value( 1 ) == 40.f,
        "Cell data should be transferred to the valid polygons" );
}

void test_multiple_pieces()
{
    const auto file = absl::StrCat( geode::DATA_PATH, "two_pieces.vtp" );
    const auto surfaces = geode::load_polygonal_surface< 3 >( file );
    geode::OpenGeodeIOMeshException::test( surfaces.size() == 2,
        "Each piece should be loaded as a separate mesh: should be 2, get ",
        surfaces.size() );
    check( *surfaces[0], { 4, 1 }, {}, {} );
    check( *surfaces[1], { 5, 2 }, {}, {} );
    const auto vertices = surfaces[1]->polygon_vertices( 1 );
    geode::OpenGeodeIOMeshException::test(
        vertices.size() == 3 && vertices[0] == 1 && vertices[1] == 4
            && vertices[2] == 2,
        "Second piece polygons should reference second piece vertices" );
    const auto& manager = surfaces[1]->vertex_attribute_manager();
    const auto ids = manager.attribute_ids_matching_name( "value" );
    geode::OpenGeodeIOMeshException::test( ids && ids->size() == 1,
        "Second piece should have one value attribute" );
    geode::OpenGeodeIOMeshException::test(
        manager.find_generic_attribute( ids->at( 0 ) )->generic_value( 4 )
            == 8.5f,
        "Point data of the second piece should be loaded" );
}

void test_crs_names()
{
    geode::OpenGeodeIOMeshException::test(
        geode::detail::crs_array_name( 2, "map" ) == "CRS2D_map",
        "CRS array name should be CRS2D_map" );
    const auto parsed = geode::detail::parse_crs_array_name( "CRS3D_utm 31" );
    geode::OpenGeodeIOMeshException::test(
        parsed && parsed->first == 3 && parsed->second == "utm 31",
        "CRS3D_utm 31 should be parsed as dimension 3 and name utm 31" );
    for( const auto invalid : { "CRS4D_x", "CRS3D_", "crs3D_x", "temperature",
             "CRS0D_x", "CRS3X_x", "CRS" } )
    {
        geode::OpenGeodeIOMeshException::test(
            !geode::detail::parse_crs_array_name( invalid ), "Array name ",
            invalid, " should not be parsed as a CRS array name" );
    }

    pugi::xml_document document;
    auto field_data = document.append_child( "FieldData" );
    const std::vector< std::string > values{ "a b", "\xC3\xA9" };
    geode::detail::write_ascii_string_array(
        field_data, geode::detail::CRS_FIELD_DATA, values );
    geode::OpenGeodeIOMeshException::test( !field_data.child( "DataArray" ),
        "String array should not be written in a DataArray element" );
    const auto data_array = field_data.child( "Array" );
    geode::OpenGeodeIOMeshException::test( static_cast< bool >( data_array ),
        "String array should be written in an Array element" );
    geode::OpenGeodeIOMeshException::test(
        std::string_view{ data_array.attribute( "type" ).value() } == "String"
            && std::string_view{ data_array.attribute( "Name" ).value() }
                   == "OpenGeode_CRS"
            && data_array.attribute( "NumberOfTuples" ).as_uint() == 2
            && std::string_view{ data_array.attribute( "format" ).value() }
                   == "ascii",
        "String Array attributes should be written" );
    geode::OpenGeodeIOMeshException::test(
        absl::StripAsciiWhitespace( data_array.child_value() )
            == "97 32 98 0 195 169 0",
        "String Array should contain unsigned bytes ended by 0, got: ",
        data_array.child_value() );
    geode::OpenGeodeIOMeshException::test(
        geode::detail::read_ascii_string_array( data_array ) == values,
        "String Array should be read back" );
    geode::OpenGeodeIOMeshException::test(
        geode::detail::read_ascii_string_array( field_data.child( "Missing" ) )
            .empty(),
        "Missing String Array should be read as empty" );
}

// Parses the XML part of a VTK file, the raw AppendedData is left out
pugi::xml_node load_vtk_dataset( pugi::xml_document& document,
    std::string_view filename,
    std::string_view dataset_type )
{
    std::ifstream file{ geode::to_string( filename ), std::ios::binary };
    std::string content{ std::istreambuf_iterator< char >{ file },
        std::istreambuf_iterator< char >{} };
    const auto appended = content.find( "<AppendedData" );
    if( appended != std::string::npos )
    {
        content.resize( appended );
        content.append( "</VTKFile>" );
    }
    geode::OpenGeodeIOMeshException::test(
        document.load_buffer( content.data(), content.size() ), "[TEST] ",
        filename, " should be a valid XML file" );
    return document.child( "VTKFile" )
        .child( geode::to_string( dataset_type ).c_str() );
}

pugi::xml_node find_data_array(
    const pugi::xml_node& parent, std::string_view name )
{
    return parent.find_child_by_attribute(
        "DataArray", "Name", geode::to_string( name ).c_str() );
}

// String arrays of the FieldData are written in <Array> elements, as the VTK
// XML writer does: vtk.js rejects String arrays stored in <DataArray>
std::vector< std::string > read_field_data(
    const pugi::xml_node& dataset, std::string_view name )
{
    const auto field_data = dataset.child( "FieldData" );
    geode::OpenGeodeIOMeshException::test( !find_data_array( field_data, name ),
        "[TEST] FieldData ", name, " should not be written in a DataArray" );
    return geode::detail::read_ascii_string_array(
        field_data.find_child_by_attribute(
            "Array", "Name", geode::to_string( name ).c_str() ) );
}

void check_crs_array( const pugi::xml_node& point_data, std::string_view name )
{
    const auto data_array = find_data_array( point_data, name );
    geode::OpenGeodeIOMeshException::test(
        data_array, "[TEST] PointData ", "should have the CRS array ", name );
    geode::OpenGeodeIOMeshException::test(
        std::string_view{ data_array.attribute( "type" ).value() } == "Float64"
            && data_array.attribute( "NumberOfComponents" ).as_uint() == 3,
        "[TEST] CRS array ", name, " should be Float64 with 3 components" );
}

geode::Point3D utm_point( geode::index_t vertex )
{
    return geode::Point3D{ { 1000. + vertex, 2000. + 2. * vertex, 10. } };
}

void test_crs_export()
{
    auto surface = geode::TriangulatedSurface3D::create();
    auto builder = geode::TriangulatedSurfaceBuilder3D::create( *surface );
    builder->create_point( geode::Point3D{ { 0, 0, 0 } } );
    builder->create_point( geode::Point3D{ { 1, 0, 0 } } );
    builder->create_point( geode::Point3D{ { 0, 1, 0 } } );
    builder->create_triangle( { 0, 1, 2 } );
    auto& vertex_manager = surface->vertex_attribute_manager();
    auto main_builder =
        builder->main_coordinate_reference_system_manager_builder();
    main_builder.register_coordinate_reference_system(
        "utm", std::make_shared< geode::AttributeCoordinateReferenceSystem3D >(
                   vertex_manager, "utm" ) );
    auto& utm = main_builder.coordinate_reference_system( "utm" );
    for( const auto v : geode::Range{ surface->nb_vertices() } )
    {
        utm.set_point( v, utm_point( v ) );
    }
    main_builder.set_active_coordinate_reference_system( "utm" );
    auto map_builder =
        geode::CoordinateReferenceSystemManagersBuilder3D{ *surface }
            .coordinate_reference_system_manager_builder2D();
    map_builder.register_coordinate_reference_system(
        "map", std::make_shared< geode::AttributeCoordinateReferenceSystem2D >(
                   vertex_manager, "map" ) );
    auto& map = map_builder.coordinate_reference_system( "map" );
    for( const auto v : geode::Range{ surface->nb_vertices() } )
    {
        map.set_point( v, geode::Point2D{ { 5. * v, -5. * v } } );
    }
    auto temperature =
        create_attribute< double >( vertex_manager, "temperature", 0. );
    for( const auto v : geode::Range{ surface->nb_vertices() } )
    {
        temperature->set_value( v, 20. + v );
    }
    geode::save_triangulated_surface( *surface, "crs_export.vtp" );

    pugi::xml_document document;
    const auto poly_data =
        load_vtk_dataset( document, "crs_export.vtp", "PolyData" );
    const auto point_data = poly_data.child( "Piece" ).child( "PointData" );
    check_crs_array( point_data, "CRS3D_points" );
    check_crs_array( point_data, "CRS2D_map" );
    geode::OpenGeodeIOMeshException::test(
        find_data_array( point_data, "temperature" ),
        "[TEST] PointData should have the temperature array" );
    for( const auto name : { "utm", "map", "points", "CRS3D_utm" } )
    {
        geode::OpenGeodeIOMeshException::test(
            !find_data_array( point_data, name ),
            "[TEST] PointData should not have an array named ", name );
    }
    geode::OpenGeodeIOMeshException::test( poly_data.child( "FieldData" ),
        "[TEST] PolyData should have FieldData" );
    const auto crs_names =
        read_field_data( poly_data, geode::detail::CRS_FIELD_DATA );
    geode::OpenGeodeIOMeshException::test(
        crs_names == std::vector< std::string >{ "CRS2D_map", "CRS3D_points" },
        "[TEST] Wrong OpenGeode_CRS FieldData: ",
        absl::StrJoin( crs_names, ", " ) );
    const auto active_names =
        read_field_data( poly_data, geode::detail::ACTIVE_CRS_FIELD_DATA );
    geode::OpenGeodeIOMeshException::test(
        active_names == std::vector< std::string >{ "CRS3D_utm" },
        "[TEST] Wrong OpenGeode_active_CRS FieldData: ",
        absl::StrJoin( active_names, ", " ) );

    const auto reload =
        geode::load_one( geode::load_polygonal_surface< 3 >( "crs_export.vtp" ),
            "crs_export.vtp" );
    for( const auto v : geode::Range{ surface->nb_vertices() } )
    {
        geode::OpenGeodeIOMeshException::test(
            reload->point( v ) == utm_point( v ),
            "[TEST] Points should be the coordinates of the active CRS" );
    }
}

void test_crs_export_empty()
{
    auto surface = geode::TriangulatedSurface3D::create();
    geode::CoordinateReferenceSystemManagersBuilder3D{ *surface }
        .coordinate_reference_system_manager_builder2D()
        .register_coordinate_reference_system( "map",
            std::make_shared< geode::AttributeCoordinateReferenceSystem2D >(
                surface->vertex_attribute_manager(), "map" ) );
    geode::save_triangulated_surface( *surface, "crs_export_empty.vtp" );

    pugi::xml_document document;
    const auto poly_data =
        load_vtk_dataset( document, "crs_export_empty.vtp", "PolyData" );
    const auto crs_names =
        read_field_data( poly_data, geode::detail::CRS_FIELD_DATA );
    geode::OpenGeodeIOMeshException::test(
        crs_names == std::vector< std::string >{ "CRS2D_map" },
        "[TEST] Wrong OpenGeode_CRS FieldData on an empty mesh: ",
        absl::StrJoin( crs_names, ", " ) );
    const auto active_names =
        read_field_data( poly_data, geode::detail::ACTIVE_CRS_FIELD_DATA );
    geode::OpenGeodeIOMeshException::test(
        active_names == std::vector< std::string >{ "CRS3D_points" },
        "[TEST] Wrong OpenGeode_active_CRS FieldData on an empty mesh: ",
        absl::StrJoin( active_names, ", " ) );
    const auto point_data = poly_data.child( "Piece" ).child( "PointData" );
    for( const auto& data_array : point_data.children( "DataArray" ) )
    {
        geode::OpenGeodeIOMeshException::test(
            !geode::detail::parse_crs_array_name(
                data_array.attribute( "Name" ).value() ),
            "[TEST] An empty mesh should have no CRS PointData array" );
    }

    const auto reload = geode::load_one(
        geode::load_polygonal_surface< 3 >( "crs_export_empty.vtp" ),
        "crs_export_empty.vtp" );
    geode::OpenGeodeIOMeshException::test( reload->nb_vertices() == 0,
        "[TEST] Reloaded empty surface should have no vertex" );
    const auto& manager2D = reload->coordinate_reference_system_manager2D();
    geode::OpenGeodeIOMeshException::test(
        manager2D.nb_coordinate_reference_systems() == 1
            && manager2D.coordinate_reference_system_exists( "map" ),
        "[TEST] Reloaded empty surface should have the map CRS" );
}

template < geode::index_t dimension >
void check_crs_non_transferable( const geode::PolygonalSurface3D& surface,
    const geode::CoordinateReferenceSystemManager< dimension >& manager )
{
    for( const auto& name : manager.coordinate_reference_system_names() )
    {
        const auto* crs = dynamic_cast<
            const geode::AttributeCoordinateReferenceSystem< dimension >* >(
            &manager.find_coordinate_reference_system( name ) );
        geode::OpenGeodeIOMeshException::test(
            crs != nullptr, "[TEST] CRS ", name, " should be attribute based" );
        const auto attribute =
            surface.vertex_attribute_manager().find_generic_attribute(
                crs->attribute_id() );
        geode::OpenGeodeIOMeshException::test(
            !attribute->properties().transferable, "[TEST] CRS ", name,
            " attribute should not be transferable" );
    }
}

// Checks a surface loaded from the file written by test_crs_export
void check_crs_export_surface( const geode::PolygonalSurface3D& surface )
{
    const auto& manager3D = surface.coordinate_reference_system_manager3D();
    auto names3D = manager3D.coordinate_reference_system_names();
    absl::c_sort( names3D );
    geode::OpenGeodeIOMeshException::test(
        std::vector< std::string >( names3D.begin(), names3D.end() )
            == std::vector< std::string >{ "points", "utm" },
        "[TEST] Wrong 3D CRS names: ", absl::StrJoin( names3D, ", " ) );
    geode::OpenGeodeIOMeshException::test(
        surface.main_coordinate_reference_system_manager()
                .active_coordinate_reference_system_name()
            == "utm",
        "[TEST] Active CRS should be utm" );
    const auto& manager2D = surface.coordinate_reference_system_manager2D();
    geode::OpenGeodeIOMeshException::test(
        manager2D.nb_coordinate_reference_systems() == 1
            && manager2D.coordinate_reference_system_exists( "map" ),
        "[TEST] 2D CRS manager should only have map" );
    const std::array< geode::Point3D, 3 > original_points{ geode::Point3D{
                                                               { 0, 0, 0 } },
        geode::Point3D{ { 1, 0, 0 } }, geode::Point3D{ { 0, 1, 0 } } };
    geode::OpenGeodeIOMeshException::test( surface.nb_vertices() == 3,
        "[TEST] Reloaded surface should have 3 vertices" );
    const auto& points = manager3D.find_coordinate_reference_system( "points" );
    const auto& utm = manager3D.find_coordinate_reference_system( "utm" );
    const auto& map = manager2D.find_coordinate_reference_system( "map" );
    for( const auto v : geode::Range{ surface.nb_vertices() } )
    {
        geode::OpenGeodeIOMeshException::test(
            points.point( v ) == original_points[v],
            "[TEST] Wrong points CRS value at vertex ", v );
        geode::OpenGeodeIOMeshException::test( utm.point( v ) == utm_point( v ),
            "[TEST] Wrong utm CRS value at vertex ", v );
        geode::OpenGeodeIOMeshException::test(
            map.point( v ) == geode::Point2D{ { 5. * v, -5. * v } },
            "[TEST] Wrong map CRS value at vertex ", v );
        geode::OpenGeodeIOMeshException::test(
            surface.point( v ) == utm_point( v ),
            "[TEST] Mesh points should be the active CRS values" );
    }
    const auto& vertex_manager = surface.vertex_attribute_manager();
    for( const auto name : { "CRS2D_map", "CRS3D_points" } )
    {
        geode::OpenGeodeIOMeshException::test(
            !has_attribute( vertex_manager, name ), "[TEST] CRS array ", name,
            " should not be loaded as attribute" );
    }
    check_crs_non_transferable( surface, manager3D );
    check_crs_non_transferable( surface, manager2D );
    geode::OpenGeodeIOMeshException::test(
        has_attribute( vertex_manager, "temperature" ),
        "[TEST] temperature attribute should be loaded" );
}

void test_crs_round_trip()
{
    const auto surface =
        geode::load_one( geode::load_polygonal_surface< 3 >( "crs_export.vtp" ),
            "crs_export.vtp" );
    check_crs_export_surface( *surface );
}

void test_crs_resaved_by_vtk()
{
    // crs_export.vtp re-saved by VTK XML writer: the FieldData metadata are
    // stored in <Array> elements, in binary and appended formats
    for( const auto filename :
        { "crs_export_resaved_binary.vtp", "crs_export_resaved_appended.vtp" } )
    {
        const auto file = absl::StrCat( geode::DATA_PATH, filename );
        geode::Logger::info( "[TEST] Loading ", filename );
        const auto surface = geode::load_one(
            geode::load_polygonal_surface< 3 >( file ), filename );
        check_crs_export_surface( *surface );
    }
}

void test_crs_array_metadata( std::string_view element )
{
    // FieldData metadata stored in ascii format in <Array> elements (VTK and
    // current OpenGeode exports) or in <DataArray> elements (former OpenGeode
    // exports)
    const auto surface = load_file(
        absl::StrCat( "crs_", element, "_metadata.vtp" ),
        absl::StrCat( "<?xml version=\"1.0\"?>\n<VTKFile type=\"PolyData\" "
                      "version=\"1.0\" byte_order=\"LittleEndian\">\n"
                      "<PolyData>\n<FieldData><",
            element,
            " type=\"String\" Name=\"OpenGeode_CRS\" NumberOfTuples=\"1\" "
            "format=\"ascii\">67 82 83 50 68 95 109 97 112 0</",
            element, "><", element,
            " type=\"String\" Name=\"OpenGeode_active_CRS\" "
            "NumberOfTuples=\"1\" format=\"ascii\">67 82 83 51 68 95 117 116 "
            "109 0</",
            element,
            "></FieldData>\n<Piece NumberOfPoints=\"4\" "
            "NumberOfPolys=\"1\">\n",
            ascii_points(), ascii_polys( "0 1 2", "3" ),
            "<PointData><DataArray type=\"Float64\" Name=\"CRS2D_map\" "
            "NumberOfComponents=\"3\" format=\"ascii\">0 0 0 1 1 0 2 2 0 3 3 "
            "0</DataArray></PointData>\n</Piece>\n</PolyData>\n</"
            "VTKFile>\n" ) );
    const auto& manager2D = surface->coordinate_reference_system_manager2D();
    geode::OpenGeodeIOMeshException::test(
        manager2D.coordinate_reference_system_exists( "map" ),
        "[TEST] map CRS should be read from <", element, "> metadata" );
    const auto& map = manager2D.find_coordinate_reference_system( "map" );
    geode::OpenGeodeIOMeshException::test(
        map.point( 3 ) == geode::Point2D{ { 3, 3 } },
        "[TEST] Wrong map CRS value" );
    geode::OpenGeodeIOMeshException::test(
        surface->main_coordinate_reference_system_manager()
                .active_coordinate_reference_system_name()
            == "utm",
        "[TEST] Active CRS should be utm" );
    geode::OpenGeodeIOMeshException::test(
        !has_attribute( surface->vertex_attribute_manager(), "CRS2D_map" ),
        "[TEST] CRS2D_map should not be loaded as attribute" );
}

void test_crs_unparseable_name()
{
    // A listed name that is not a CRS array name stays a normal attribute
    const auto surface = load_file( "crs_unparseable_name.vtp",
        absl::StrCat( "<?xml version=\"1.0\"?>\n<VTKFile type=\"PolyData\" "
                      "version=\"1.0\" byte_order=\"LittleEndian\">\n"
                      "<PolyData>\n<FieldData><DataArray type=\"String\" "
                      "Name=\"OpenGeode_CRS\" NumberOfTuples=\"1\" "
                      "format=\"ascii\">116 101 109 112 0</DataArray>"
                      "</FieldData>\n<Piece NumberOfPoints=\"4\" "
                      "NumberOfPolys=\"1\">\n",
            ascii_points(), ascii_polys( "0 1 2", "3" ),
            "<PointData><DataArray type=\"Float64\" Name=\"temp\" "
            "format=\"ascii\">1 2 3 4</DataArray></PointData>\n</Piece>\n"
            "</PolyData>\n</VTKFile>\n" ) );
    geode::OpenGeodeIOMeshException::test(
        has_attribute( surface->vertex_attribute_manager(), "temp" ),
        "[TEST] Unparseable listed name should stay a normal attribute" );
}

void test_crs_without_metadata()
{
    const auto surface = load_file( "crs_without_metadata.vtp",
        vtp_file( "", "NumberOfPoints=\"4\" NumberOfPolys=\"1\"",
            absl::StrCat( ascii_points(), ascii_polys( "0 1 2", "3" ),
                "<PointData><DataArray type=\"Float64\" Name=\"CRS3D_x\" "
                "NumberOfComponents=\"3\" format=\"ascii\">1 2 3 4 5 6 7 8 9 "
                "10 11 12</DataArray></PointData>\n" ) ) );
    geode::OpenGeodeIOMeshException::test(
        has_attribute( surface->vertex_attribute_manager(), "CRS3D_x" ),
        "[TEST] CRS3D_x should be loaded as attribute without metadata" );
    const auto& manager3D = surface->coordinate_reference_system_manager3D();
    geode::OpenGeodeIOMeshException::test(
        manager3D.nb_coordinate_reference_systems() == 1
            && manager3D.coordinate_reference_system_exists( "points" )
            && surface->coordinate_reference_system_manager2D()
                       .nb_coordinate_reference_systems()
                   == 0,
        "[TEST] Only the points CRS should exist without metadata" );
}

void test_crs_active_without_points()
{
    // Active CRS utm and no CRS array: the default points CRS is dropped
    const auto surface = load_file( "crs_active_without_points.vtp",
        absl::StrCat( "<?xml version=\"1.0\"?>\n<VTKFile type=\"PolyData\" "
                      "version=\"1.0\" byte_order=\"LittleEndian\">\n"
                      "<PolyData>\n<FieldData><DataArray type=\"String\" "
                      "Name=\"OpenGeode_active_CRS\" NumberOfTuples=\"1\" "
                      "format=\"ascii\">67 82 83 51 68 95 117 116 109 "
                      "0</DataArray></FieldData>\n<Piece NumberOfPoints=\"4\" "
                      "NumberOfPolys=\"1\">\n",
            ascii_points(), ascii_polys( "0 1 2", "3" ),
            "</Piece>\n</PolyData>\n</VTKFile>\n" ) );
    const auto& manager3D = surface->coordinate_reference_system_manager3D();
    geode::OpenGeodeIOMeshException::test(
        manager3D.nb_coordinate_reference_systems() == 1
            && manager3D.active_coordinate_reference_system_name() == "utm",
        "[TEST] Only the active utm CRS should exist" );
    geode::OpenGeodeIOMeshException::test(
        surface->point( 3 ) == geode::Point3D{ { 1, 1, 0 } },
        "[TEST] utm CRS should have the Points coordinates" );
    geode::OpenGeodeIOMeshException::test(
        !has_attribute( surface->vertex_attribute_manager(), "points" ),
        "[TEST] The dropped points CRS attribute should be deleted" );
}

// Reads a Float64 DataArray of a written VTK file from its raw AppendedData
std::vector< double > read_appended_float64(
    std::string_view filename, const pugi::xml_node& data_array )
{
    std::ifstream file{ geode::to_string( filename ), std::ios::binary };
    const std::string content{ std::istreambuf_iterator< char >{ file },
        std::istreambuf_iterator< char >{} };
    constexpr std::string_view APPENDED{ "<AppendedData encoding=\"raw\">_" };
    const auto appended = content.find( APPENDED );
    geode::OpenGeodeIOMeshException::test( appended != std::string::npos,
        "[TEST] ", filename, " should have raw AppendedData" );
    geode::OpenGeodeIOMeshException::test(
        std::string_view{ data_array.attribute( "type" ).value() } == "Float64",
        "[TEST] DataArray should be Float64" );
    const auto start = appended + APPENDED.size()
                       + data_array.attribute( "offset" ).as_ullong();
    uint64_t nb_bytes{ 0 };
    content.copy(
        reinterpret_cast< char* >( &nb_bytes ), sizeof( nb_bytes ), start );
    std::vector< double > values( nb_bytes / sizeof( double ) );
    content.copy( reinterpret_cast< char* >( values.data() ), nb_bytes,
        start + sizeof( nb_bytes ) );
    return values;
}

geode::Point3D position_1d( geode::index_t vertex )
{
    return geode::Point3D{ { 100. + vertex, 200., -10. * vertex } };
}

// Registers an active 3D CRS position on a 1D mesh holding vertices at x = 2v
template < typename Mesh >
void register_position_1d( Mesh& mesh, geode::index_t nb_vertices )
{
    auto& vertex_manager = mesh.vertex_attribute_manager();
    auto crs_builder = geode::CoordinateReferenceSystemManagersBuilder1D{ mesh }
                           .coordinate_reference_system_manager_builder3D();
    crs_builder.register_coordinate_reference_system( "position",
        std::make_shared< geode::AttributeCoordinateReferenceSystem3D >(
            vertex_manager, "position" ) );
    auto& position = crs_builder.coordinate_reference_system( "position" );
    for( const auto v : geode::Range{ nb_vertices } )
    {
        position.set_point( v, position_1d( v ) );
    }
    crs_builder.set_active_coordinate_reference_system( "position" );
}

void check_1d_file( std::string_view filename, geode::index_t nb_vertices )
{
    pugi::xml_document document;
    const auto poly_data = load_vtk_dataset( document, filename, "PolyData" );
    const auto piece = poly_data.child( "Piece" );
    geode::OpenGeodeIOMeshException::test(
        piece.attribute( "NumberOfPoints" ).as_uint() == nb_vertices,
        "[TEST] Wrong number of points in ", filename );
    const auto points = read_appended_float64(
        filename, find_data_array( piece.child( "Points" ), "Points" ) );
    const auto positions = read_appended_float64( filename,
        find_data_array( piece.child( "PointData" ), "CRS3D_position" ) );
    geode::OpenGeodeIOMeshException::test(
        points.size() == 3 * nb_vertices && positions.size() == 3 * nb_vertices,
        "[TEST] Points and CRS3D_position should have 3 values per vertex "
        "in ",
        filename );
    for( const auto v : geode::Range{ nb_vertices } )
    {
        geode::OpenGeodeIOMeshException::test(
            geode::Point3D{
                { points[3 * v], points[3 * v + 1], points[3 * v + 2] } }
                == geode::Point3D{ { 2. * v, 0, 0 } },
            "[TEST] Points should be the native coordinates padded with "
            "zeros in ",
            filename );
        geode::OpenGeodeIOMeshException::test(
            geode::Point3D{ { positions[3 * v], positions[3 * v + 1],
                positions[3 * v + 2] } }
                == position_1d( v ),
            "[TEST] Wrong CRS3D_position value in ", filename );
    }
    const auto crs_names =
        read_field_data( poly_data, geode::detail::CRS_FIELD_DATA );
    geode::OpenGeodeIOMeshException::test(
        crs_names == std::vector< std::string >{ "CRS3D_position" },
        "[TEST] Wrong OpenGeode_CRS FieldData in ", filename, ": ",
        absl::StrJoin( crs_names, ", " ) );
    const auto active_names =
        read_field_data( poly_data, geode::detail::ACTIVE_CRS_FIELD_DATA );
    geode::OpenGeodeIOMeshException::test(
        active_names == std::vector< std::string >{ "CRS1D_points" },
        "[TEST] Wrong OpenGeode_active_CRS FieldData in ", filename, ": ",
        absl::StrJoin( active_names, ", " ) );
}

void test_1d_meshes()
{
    auto curve = geode::EdgedCurve1D::create();
    auto curve_builder = geode::EdgedCurveBuilder1D::create( *curve );
    for( const auto v : geode::Range{ 3 } )
    {
        curve_builder->create_point( geode::Point1D{ { 2. * v } } );
    }
    curve_builder->create_edge( 0, 1 );
    curve_builder->create_edge( 1, 2 );
    register_position_1d( *curve, 3 );
    geode::save_edged_curve( *curve, "curve1d.vtp" );
    check_1d_file( "curve1d.vtp", 3 );
    pugi::xml_document document;
    const auto piece = load_vtk_dataset( document, "curve1d.vtp", "PolyData" )
                           .child( "Piece" );
    geode::OpenGeodeIOMeshException::test(
        piece.attribute( "NumberOfLines" ).as_uint() == 2,
        "[TEST] 1D curve should be written with 2 lines" );

    auto point_set = geode::PointSet1D::create();
    auto point_set_builder = geode::PointSetBuilder1D::create( *point_set );
    for( const auto v : geode::Range{ 2 } )
    {
        point_set_builder->create_point( geode::Point1D{ { 2. * v } } );
    }
    register_position_1d( *point_set, 2 );
    geode::save_point_set( *point_set, "point_set1d.vtp" );
    check_1d_file( "point_set1d.vtp", 2 );
}

int main()
{
    try
    {
        geode::OpenGeodeIOMeshLibrary::initialize();
        test_zlib_header_overflow();
        test_invalid_offsets();
        test_wrong_number_of_offsets();
        test_zero_components();
        test_unsupported_array_type();
        test_appended_offset_out_of_range();
        test_empty_polygon();
        test_multiple_pieces();
        test_crs_names();
        test_crs_export();
        test_crs_export_empty();
        test_crs_round_trip();
        test_crs_without_metadata();
        test_crs_active_without_points();
        test_crs_resaved_by_vtk();
        test_crs_array_metadata( "Array" );
        test_crs_array_metadata( "DataArray" );
        test_crs_unparseable_name();
        test_1d_meshes();

        std::vector< geode::uuid > first_vertex_attribute_ids;
        std::vector< geode::uuid > first_polygon_attribute_ids;
        run_test( "dfn1_ascii.vtp", { 187, 10 }, first_vertex_attribute_ids,
            first_polygon_attribute_ids );
        std::vector< geode::uuid > second_polygon_attribute_ids;
        run_test( "dfn2_mesh_compressed.vtp", { 33413, 58820 }, {},
            second_polygon_attribute_ids );
        std::vector< geode::uuid > third_polygon_attribute_ids;
        run_test( "dfn2_mesh_append_encoded.vtp", { 33413, 58820 }, {},
            third_polygon_attribute_ids );
        std::vector< geode::uuid > fourth_polygon_attribute_ids;
        run_test( "dfn2_mesh_append_encoded_compressed.vtp", { 33413, 58820 },
            {}, fourth_polygon_attribute_ids );
        std::vector< geode::uuid > raw_polygon_attribute_ids;
        run_test( "dfn2_mesh_append_raw_compressed.vtp", { 33413, 58820 }, {},
            raw_polygon_attribute_ids );
        std::vector< geode::uuid > fifth_vertex_attribute_ids;
        std::vector< geode::uuid > fifth_polygon_attribute_ids;
        run_test( "dfn3.vtp", { 238819, 13032 }, fifth_vertex_attribute_ids,
            fifth_polygon_attribute_ids );

        run_encoding_tests();
        run_attribute_types_test();
        test_array_attributes();
        test_time_series();
        test_write_errors();
        test_duplicated_names();
        test_texture_files();
        test_texture_split_vertices();

        geode::Logger::info( "TEST SUCCESS" );
        return 0;
    }
    catch( ... )
    {
        return geode::geode_lippincott();
    }
}
