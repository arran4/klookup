# SPDX-FileCopyrightText: 2026 KLookup contributors
# SPDX-License-Identifier: GPL-3.0-or-later

add_executable(test_qml_presentations
    test_qml_presentations.cpp
)
target_link_libraries(test_qml_presentations Qt6::Test klookup_core KF6::WidgetsAddons Qt6::Widgets Qt6::Core Qt6::Gui Qt6::Network)
add_test(NAME test_qml_presentations COMMAND test_qml_presentations)
