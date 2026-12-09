# Copyright (c) 2019 - 2026 Geode-solutions
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.

# test-vtp and test-vtu use the VTK CRS helpers, which need pugixml, also when
# the tests are built against an installed OpenGeode-IO
if(NOT TARGET pugixml::pugixml)
    find_package(pugixml REQUIRED CONFIG)
endif()

add_geode_test(
    SOURCE "test-dot.cpp"
    DEPENDENCIES
        OpenGeode::basic
        OpenGeode::mesh
        ${PROJECT_NAME}::mesh
)
add_geode_test(
    SOURCE "test-dxf.cpp"
    DEPENDENCIES
        OpenGeode::basic
        OpenGeode::mesh
        ${PROJECT_NAME}::mesh
)
add_geode_test(
    SOURCE "test-gexf.cpp"
    DEPENDENCIES
        OpenGeode::basic
        OpenGeode::mesh
        ${PROJECT_NAME}::mesh
)
add_geode_test(
    SOURCE "test-obj.cpp"
    DEPENDENCIES
        OpenGeode::basic
        OpenGeode::mesh
        ${PROJECT_NAME}::mesh
)
add_geode_test(
    SOURCE "test-ply.cpp"
    DEPENDENCIES
        OpenGeode::basic
        OpenGeode::mesh
        ${PROJECT_NAME}::mesh
)
add_geode_test(
    SOURCE "test-smesh-curve.cpp"
    DEPENDENCIES
        OpenGeode::basic
        OpenGeode::mesh
        ${PROJECT_NAME}::mesh
)
add_geode_test(
    SOURCE "test-smesh-trgl.cpp"
    DEPENDENCIES
        OpenGeode::basic
        OpenGeode::mesh
        ${PROJECT_NAME}::mesh
)
add_geode_test(
    SOURCE "test-stl.cpp"
    DEPENDENCIES
        OpenGeode::basic
        OpenGeode::mesh
        ${PROJECT_NAME}::mesh
)
add_geode_test(
    SOURCE "test-triangle.cpp"
    DEPENDENCIES
        OpenGeode::basic
        OpenGeode::geometry
        OpenGeode::mesh
        ${PROJECT_NAME}::mesh
)
add_geode_test(
    SOURCE "test-vti.cpp"
    DEPENDENCIES
        OpenGeode::basic
        OpenGeode::mesh
        ${PROJECT_NAME}::mesh
)
add_geode_test(
    SOURCE "test-vtp.cpp"
    DEPENDENCIES
        OpenGeode::basic
        OpenGeode::mesh
        ${PROJECT_NAME}::mesh
        pugixml::pugixml
)
add_geode_test(
    SOURCE "test-vtu.cpp"
    DEPENDENCIES
        OpenGeode::basic
        OpenGeode::mesh
        ${PROJECT_NAME}::mesh
        pugixml::pugixml
    ESSENTIAL
)

add_geode_test(
    SOURCE "test-csv.cpp"
    DEPENDENCIES
        OpenGeode::basic
        OpenGeode::mesh
        ${PROJECT_NAME}::mesh
    ESSENTIAL
)

add_geode_test(
    SOURCE "test-pnt.cpp"
    DEPENDENCIES
        OpenGeode::basic
        OpenGeode::geometry
        OpenGeode::mesh
        ${PROJECT_NAME}::mesh
)