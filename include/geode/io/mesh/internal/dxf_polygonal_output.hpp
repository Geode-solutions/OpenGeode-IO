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

#include <string>
#include <string_view>
#include <vector>

#include <geode/mesh/io/polygonal_surface_output.hpp>

namespace geode
{
    FORWARD_DECLARATION_DIMENSION_CLASS( PolygonalSurface );
    ALIAS_3D( PolygonalSurface );
} // namespace geode

namespace geode
{
    namespace internal
    {
        /*!
         * Writes an ASCII DXF with one 3DFACE per polygon,
         * which must have 3 or 4 vertices: see
         * write_dxf_surface.
         */
        class DXFPolygonalOutput final : public PolygonalSurfaceOutput< 3 >
        {
        public:
            explicit DXFPolygonalOutput( std::string_view filename )
                : PolygonalSurfaceOutput< 3 >( filename )
            {
            }

            static std::string_view extension()
            {
                static constexpr auto EXT = "dxf";
                return EXT;
            }

            std::vector< std::string > write(
                const PolygonalSurface3D &surface ) const final;

            /*!
             * A surface is saveable when every polygon has at most 4
             * vertices, the corners of a 3DFACE.
             */
            [[nodiscard]] bool is_saveable(
                const PolygonalSurface3D &surface ) const final;
        };
    } // namespace internal
} // namespace geode
