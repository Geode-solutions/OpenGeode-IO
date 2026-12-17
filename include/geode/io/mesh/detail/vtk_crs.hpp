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

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <pugixml.hpp>

#include <absl/strings/numbers.h>
#include <absl/strings/str_cat.h>
#include <absl/strings/str_split.h>
#include <absl/types/span.h>

#include <geode/basic/types.hpp>

#include <geode/io/mesh/common.hpp>

namespace geode
{
    namespace detail
    {
        // Name of the FieldData array listing the CRS names of each dimension
        inline constexpr std::string_view CRS_FIELD_DATA = "OpenGeode_CRS";
        // Name of the FieldData array listing the active CRS names
        inline constexpr std::string_view ACTIVE_CRS_FIELD_DATA =
            "OpenGeode_active_CRS";
        // Name of the default CRS of a mesh, it matches the name used by
        // OpenGeode for the CRS storing the mesh vertex coordinates
        inline constexpr std::string_view DEFAULT_CRS_NAME = "points";

        // Name of the array storing the coordinates of a CRS:
        // "CRS<dimension>D_<crs_name>"
        inline std::string crs_array_name(
            local_index_t dimension, std::string_view crs_name )
        {
            return absl::StrCat( "CRS", dimension, "D_", crs_name );
        }

        // Inverse of crs_array_name: returns the dimension (1 to 3) and the
        // CRS name, or nullopt if array_name is not a CRS array name
        inline std::optional< std::pair< local_index_t, std::string > >
            parse_crs_array_name( std::string_view array_name )
        {
            static constexpr std::string_view PREFIX = "CRS";
            static constexpr std::string_view SEPARATOR = "D_";
            constexpr auto NAME_START = PREFIX.size() + 1 + SEPARATOR.size();
            if( array_name.size() <= NAME_START
                || array_name.substr( 0, PREFIX.size() ) != PREFIX
                || array_name.substr( PREFIX.size() + 1, SEPARATOR.size() )
                       != SEPARATOR )
            {
                return std::nullopt;
            }
            const auto digit = array_name[PREFIX.size()];
            if( digit < '1' || digit > '3' )
            {
                return std::nullopt;
            }
            return std::make_pair( static_cast< local_index_t >( digit - '0' ),
                std::string{ array_name.substr( NAME_START ) } );
        }

        // Appends a VTK String array in ascii format: each string is written
        // as its unsigned bytes followed by a 0. Like the VTK XML writer, it
        // uses an <Array> element: <DataArray> is kept for numeric arrays and
        // some readers (e.g. vtk.js) reject String arrays stored in it.
        inline void write_ascii_string_array( pugi::xml_node& parent,
            std::string_view name,
            absl::Span< const std::string > values )
        {
            auto data_array = parent.append_child( "Array" );
            data_array.append_attribute( "type" ).set_value( "String" );
            data_array.append_attribute( "Name" ).set_value(
                std::string{ name }.c_str() );
            data_array.append_attribute( "NumberOfTuples" )
                .set_value(
                    static_cast< unsigned long long >( values.size() ) );
            data_array.append_attribute( "format" ).set_value( "ascii" );
            std::string content;
            for( const auto& value : values )
            {
                for( const auto character : value )
                {
                    absl::StrAppend( &content,
                        static_cast< unsigned char >( character ), " " );
                }
                absl::StrAppend( &content, "0 " );
            }
            if( !content.empty() )
            {
                content.pop_back();
            }
            data_array.text().set( content.c_str() );
        }

        // Splits the bytes of a VTK String array: each string is ended by a 0
        inline std::vector< std::string > split_string_array_bytes(
            absl::Span< const uint8_t > bytes )
        {
            std::vector< std::string > values;
            std::string current;
            for( const auto byte : bytes )
            {
                if( byte == 0 )
                {
                    values.push_back( std::move( current ) );
                    current.clear();
                    continue;
                }
                current.push_back( static_cast< char >( byte ) );
            }
            OpenGeodeIOMeshException::check_exception( current.empty(), nullptr,
                OpenGeodeException::TYPE::data,
                "[split_string_array_bytes] Last string is not ended by 0" );
            return values;
        }

        // Reads a VTK String array (<Array> or <DataArray> element) in ascii
        // format written by write_ascii_string_array. Returns an empty vector
        // on a missing node.
        inline std::vector< std::string > read_ascii_string_array(
            const pugi::xml_node& data_array )
        {
            if( !data_array )
            {
                return {};
            }
            std::vector< uint8_t > bytes;
            for( const auto token : absl::StrSplit( data_array.child_value(),
                     absl::ByAnyChar( " \t\n\r" ), absl::SkipEmpty() ) )
            {
                unsigned int byte;
                OpenGeodeIOMeshException::check_exception(
                    absl::SimpleAtoi( token, &byte ) && byte <= 255, nullptr,
                    OpenGeodeException::TYPE::data,
                    "[read_ascii_string_array] Invalid byte value: ", token );
                bytes.push_back( static_cast< uint8_t >( byte ) );
            }
            return split_string_array_bytes( bytes );
        }
    } // namespace detail
} // namespace geode
