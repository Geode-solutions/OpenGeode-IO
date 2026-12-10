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

#include <geode/io/model/detail/vtm_brep_output.hpp>

#include <string>
#include <vector>

#include <geode/model/representation/core/brep.hpp>

#include <geode/io/model/detail/vtm_output.hpp>

namespace
{
    class VTMBRepOutputImpl
        : public geode::detail::VTMOutputImpl< geode::BRep, 3 >
    {
    public:
        VTMBRepOutputImpl( std::string_view filename, const geode::BRep& brep )
            : geode::detail::VTMOutputImpl< geode::BRep, 3 >{ filename, brep }
        {
        }

    private:
        void write_piece( pugi::xml_node& object ) final
        {
            const auto counter = this->write_corners_lines_surfaces( object );
            this->write_blocks( object, counter );
        }
    };
} // namespace

namespace geode
{
    namespace detail
    {
        std::vector< std::string > VTMBRepOutput::write(
            const BRep& brep ) const
        {
            VTMBRepOutputImpl impl{ filename(), brep };
            impl.write_file();
            return impl.files();
        }
    } // namespace detail
} // namespace geode
