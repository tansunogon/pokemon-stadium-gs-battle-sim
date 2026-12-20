// 使い方: battle_sim [ケースのファイル]   （省略時と - は標準入力）
#include <fstream>
#include <iostream>

#include "battle.hpp"
#include "case.hpp"

int main(int argc, char** argv) {
    std::string path = argc > 1 ? argv[1] : "-";
    if (argc > 2 || path == "-h" || path == "--help") {
        std::cerr << "使い方: battle_sim [ケースのファイル]\n";
        return 2;
    }
    try {
        Case c;
        if (path == "-") {
            c = parseCase(std::cin);
        } else {
            std::ifstream f(path, std::ios::binary);
            if (!f) {
                std::cerr << path << ": 開けません\n";
                return 2;
            }
            c = parseCase(f);
        }
        std::cout << Battle(c).run(std::cerr);
    } catch (const CaseError& e) {
        std::cerr << e.line << ": " << e.what() << "\n";
        return 1;
    }
    return 0;
}
