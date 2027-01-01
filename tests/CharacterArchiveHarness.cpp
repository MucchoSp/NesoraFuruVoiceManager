#include "CharacterArchive.h"
#include <iostream>

int wmain(int argc, wchar_t** argv)
{
    try {
        if (argc != 4) return 2;
        if (std::wstring(argv[1]) == L"export") {
            const auto archive = characters::Archive::Collect(argv[2]);
            archive.Write(argv[3], false);
        } else {
            const auto archive = characters::Archive::Open(argv[2]);
            archive.Install(argv[3]);
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
