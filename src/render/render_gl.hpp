// Vraies fonctions OpenGL du pilote (jamais nos remplacements).
#pragma once
#include "hooks/gl_table.hpp"

template <class Function>
bool load_gl(Function& function, const char* name) {
    function = reinterpret_cast<Function>(gl_table::address(name));
    return function != nullptr;
}
