// Ligne de commande, pour les tests. Usage : swvr_load [nom.exe [module.dll]]
// Avec un nom en argument, le programme doit deja etre lance.
#include "loader.hpp"
#include <cstdio>
#include <fcntl.h>
#include <io.h>

int wmain(int argc, wchar_t** argv) {
    _setmode(_fileno(stdout), _O_U8TEXT);
    return loader::load(argc > 1 ? argv[1] : L"stormworks64.exe", argc > 2 ? argv[2] : L"swvr_hook.dll", argc < 2,
                        [](const wchar_t* step) { std::wprintf(L"%ls\n", step); std::fflush(stdout); });
}
