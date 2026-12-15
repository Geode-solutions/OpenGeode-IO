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

#include <geode/io/model/common.hpp>

#include <geode/model/common.hpp>

#include <geode/io/mesh/common.hpp>

#include <geode/basic/types.hpp>

#include <geode/io/model/detail/vtm_brep_output.hpp>
#include <geode/io/model/detail/vtm_section_output.hpp>
#include <geode/io/model/detail/vtm_wire_output.hpp>
#include <geode/io/model/detail/vtpc_brep_output.hpp>
#include <geode/io/model/detail/vtpc_section_output.hpp>
#include <geode/io/model/detail/vtpc_wire_output.hpp>
#include <geode/io/model/internal/gid_output.hpp>
#include <geode/io/model/internal/msh_input.hpp>
#include <geode/io/model/internal/msh_output.hpp>
#include <geode/io/model/internal/svg_input.hpp>

namespace
{
    void register_brep_input()
    {
        geode::BRepInputFactory::register_creator< geode::internal::MSHInput >(
            geode::to_string( geode::internal::MSHInput::extension() ) );
    }

    void register_brep_output()
    {
        geode::BRepOutputFactory::register_creator<
            geode::internal::MSHOutput >(
            geode::to_string( geode::internal::MSHOutput::extension() ) );
        geode::BRepOutputFactory::register_creator<
            geode::detail::VTMBRepOutput >(
            geode::to_string( geode::detail::VTMBRepOutput::extension() ) );
        geode::BRepOutputFactory::register_creator<
            geode::detail::VTPCBRepOutput >(
            geode::to_string( geode::detail::VTPCBRepOutput::extension() ) );
        geode::BRepOutputFactory::register_creator<
            geode::internal::GIDOutput >(
            geode::to_string( geode::internal::GIDOutput::extension() ) );
    }

    void register_section_input()
    {
        geode::SectionInputFactory::register_creator<
            geode::internal::SVGInput >(
            geode::to_string( geode::internal::SVGInput::extension() ) );
    }

    void register_section_output()
    {
        geode::SectionOutputFactory::register_creator<
            geode::detail::VTMSectionOutput >(
            geode::to_string( geode::detail::VTMSectionOutput::extension() ) );
        geode::SectionOutputFactory::register_creator<
            geode::detail::VTPCSectionOutput >(
            geode::to_string( geode::detail::VTPCSectionOutput::extension() ) );
    }

    void register_wire_output()
    {
        geode::WireOutputFactory::register_creator<
            geode::detail::VTMWireOutput >(
            geode::to_string( geode::detail::VTMWireOutput::extension() ) );
        geode::WireOutputFactory::register_creator<
            geode::detail::VTPCWireOutput >(
            geode::to_string( geode::detail::VTPCWireOutput::extension() ) );
    }
} // namespace

namespace geode
{
    OPENGEODE_LIBRARY_IMPLEMENTATION( OpenGeodeIO, Model )
    {
        OpenGeodeModelLibrary::initialize();
        OpenGeodeIOMeshLibrary::initialize();

        register_brep_input();
        register_section_input();

        register_brep_output();
        register_section_output();
        register_wire_output();
    }
} // namespace geode
