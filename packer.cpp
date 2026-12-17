#include <cstdio>
#include <cstdlib>
#include <string>
#include "spk_packer.h"
#include "file_manager.h"

// 整包打包: spk_packer.exe <输入目录> [输出.spk] [偏移标志 1/0]
// 追加:
//   spk_packer.exe --append 旧包.spk --single 新帧.png [off_x off_y] [--stream]
//   spk_packer.exe --append 旧包.spk --multi 新帧目录 [--stream]
//   不带 --stream = mem 整包内存重组；带 --stream = 文件级逐块搬运（省内存）

static void print_usage()
{
    printf("Usage:\n");
    printf("  Pack : spk_packer.exe <input_dir> [output.spk] [use_offset 1/0]\n");
    printf("  Append single: spk_packer.exe --append <old.spk> --single <new.png> [off_x off_y] [--stream]\n");
    printf("  Append multi : spk_packer.exe --append <old.spk> --multi <dir> [--stream]\n");
}

int main(int argc, char** argv)
{
    // ===================== 追加分支 =====================
    if (argc >= 2 && std::string(argv[1]) == "--append")
    {
        if (argc < 5) { print_usage(); return 1; }

        std::string spk_path = argv[2];
        std::string mode = argv[3];
        std::string src = argv[4];

        bool stream = false;
        int32_t sx = 0, sy = 0;
        bool have_off = false;
        for (int i = 5; i < argc; ++i)
        {
            std::string a = argv[i];
            if (a == "--stream")
            {
                stream = true;
            }
            else if (!have_off && mode == "--single")
            {
                int x, y;
                if (sscanf(a.c_str(), "%d", &x) == 1)
                {
                    sx = x;
                    if (i + 1 < argc && sscanf(argv[i + 1], "%d", &y) == 1) { sy = y; ++i; }
                    have_off = true;
                }
            }
        }

        SpkInfo info;
        std::string err;
        if (!parse_spk(spk_path, info, err)) { printf("Error: %s\n", err.c_str()); return 1; }

        std::vector<NewFrame> frames;
        if (mode == "--single")
        {
            NewFrame fr;
            if (!decode_png_file(src, fr, err)) { printf("Error: %s\n", err.c_str()); return 1; }
            if (info.use_offset) { fr.ox = sx; fr.oy = sy; }
            frames.push_back(std::move(fr));
        }
        else if (mode == "--multi")
        {
            if (!collect_frames_from_dir(src, info.use_offset, frames, err))
            { printf("Error: %s\n", err.c_str()); return 1; }
        }
        else
        {
            printf("Error: unknown mode %s (use --single / --multi)\n", mode.c_str());
            return 1;
        }

        int ret = append_to_spk(spk_path, frames, stream, err);
        if (ret != 0) printf("Error: %s\n", err.c_str());
        return ret;
    }

    // ===================== 原整包打包分支 =====================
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
