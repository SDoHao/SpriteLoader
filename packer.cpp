#include <cstdio>
#include <string>
#include "spk_packer.h"
#include "file_manager.h"

// 用法: spk_packer.exe <输入目录> [输出.spk] [偏移标志 1/0]
// 不带偏移标志 = 1（有偏移）
int main(int argc, char** argv)
{
    std::string input_path = ".";
    std::string output_path = "sprites.spk";
    bool use_offset = true;

    if (argc >= 2) input_path = argv[1];
    if (argc >= 3) output_path = argv[2];
    if (argc >= 4) use_offset = (argv[3][0] != '0');

    printf("Current path: %s\n", file_manager{}.getCurrentDirectory().c_str());
    printf("Input path: %s\n", input_path.c_str());
    printf("Output path: %s\n", output_path.c_str());
    printf("use_offset: %d\n", use_offset ? 1 : 0);

    int ret = pack_sprites_to_spk(input_path, output_path, use_offset);
    return ret;
}
