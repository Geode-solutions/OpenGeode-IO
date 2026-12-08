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

#include <geode/io/mesh/internal/dxf_polygonal_output.hpp>

#include <string>
#include <vector>

#include <geode/basic/range.hpp>

#include <geode/mesh/core/polygonal_surface.hpp>

#include <geode/io/mesh/internal/dxf_common.hpp>
#include <geode/io/mesh/internal/dxf_surface_output.hpp>

namespace geode
{
    namespace internal
    {
        std::vector< std::string > DXFPolygonalOutput::write(
            const PolygonalSurface3D& surface ) const
        {
            write_dxf_surface( filename(), surface );
            return { to_string( filename() ) };
        }

        bool DXFPolygonalOutput::is_saveable(
            const PolygonalSurface3D& surface ) const
        {
            for( const auto polygon : Range{ surface.nb_polygons() } )
            {
                if( surface.nb_polygon_vertices( polygon ) > NB_3DFACE_CORNERS )
                {
                    return false;
                }
            }
            return true;
        }
    } // namespace internal
} // namespace geode
