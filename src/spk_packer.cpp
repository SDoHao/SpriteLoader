#include "spk_packer.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string>
#include <algorithm>
#include <utility>
#include "lodepng.h"
#include "file_manager.h"

static uint8_t* read_file(const char* path, size_t* out_sz)
{
    FILE* f = fopen(path, "rb");
    if (!f) return nullptr;
    fseek(f, 0, SEEK_END);
    *out_sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* buf = (uint8_t*)malloc(*out_sz);
    fread(buf, 1, *out_sz, f);
    fclose(f);
    return buf;
}

// 读取 pos.txt，按顺序返回偏移对，行数不足填充 (0,0)
static std::vector<std::pair<int32_t, int32_t>> load_pos_list(const std::string& input_dir, int expect_count)
{
    std::vector<std::pair<int32_t, int32_t>> pos_list(expect_count, { 0, 0 });
    std::string pos_path = combinePath(input_dir, "pos.txt");
    FILE* fp = fopen(pos_path.c_str(), "r");
    if (!fp) return pos_list;
    int idx = 0;
    int tx, ty;
    while (idx < expect_count && fscanf(fp, "%d %d", &tx, &ty) == 2)
    {
        pos_list[idx].first  = static_cast<int32_t>(tx);
        pos_list[idx].second = static_cast<int32_t>(ty);
        idx++;
    }
    fclose(fp);
    return pos_list;
}

bool save_png(const std::string& out_path, const std::vector<uint8_t>& rgba, uint32_t w, uint32_t h)
{
    std::vector<uint8_t> png_out;
    unsigned err = lodepng::encode(png_out, rgba.data(), w, h);
    if (err != 0)
    {
        printf("PNG encode error %s: %s\n", out_path.c_str(), lodepng_error_text(err));
        return false;
    }
    FILE* fp = fopen(out_path.c_str(), "wb");
    if (!fp)
    {
        printf("Failed open output png: %s\n", out_path.c_str());
        return false;
    }
    fwrite(png_out.data(), 1, png_out.size(), fp);
    fclose(fp);
    printf("Saved png -> %s\n", out_path.c_str());
    return true;
}

int pack_sprites_to_spk(const std::string& input_dir, const std::string& output_spk_path, bool use_offset)
{
    file_manager fm;
    std::vector<std::string> png_files;
    std::vector<file_manager::file_entry> entries = fm.listDirectory(input_dir);

    for (const auto& entry : entries)
    {
        if (entry.isDirectory) continue;
        if (endsWithPng(entry.name)) png_files.push_back(entry.name);
    }
    std::sort(png_files.begin(), png_files.end(), comparePngName);

    int img_count = static_cast<int>(png_files.size());
    if (img_count <= 0)
    {
        printf("Warning: no png files found in %s\n", input_dir.c_str());
        return 0;
    }

    auto pos_list = use_offset ? load_pos_list(input_dir, img_count)
                               : std::vector<std::pair<int32_t, int32_t>>(img_count, { 0, 0 });

    // 先全部解码到内存，再按顺序写文件
    std::vector<std::vector<uint8_t>> bufs(img_count);
    std::vector<uint32_t> ws(img_count), hs(img_count);
    std::vector<int32_t> ox(img_count), oy(img_count);

    for (int i = 0; i < img_count; ++i)
    {
        size_t png_len = 0;
        std::string full_path = combinePath(input_dir, png_files[i]);
        uint8_t* png_raw = read_file(full_path.c_str(), &png_len);
        if (!png_raw)
        {
            printf("Error open file: %s\n", full_path.c_str());
            return 1;
        }

        uint32_t w, h;
        std::vector<uint8_t> rgba;
        unsigned err = lodepng::decode(rgba, w, h, png_raw, png_len);
        free(png_raw);
        if (err != 0)
        {
            printf("Decode error %s: %s\n", full_path.c_str(), lodepng_error_text(err));
            return 1;
        }

        ws[i] = w;
        hs[i] = h;
        ox[i] = pos_list[i].first;
        oy[i] = pos_list[i].second;
        bufs[i] = std::move(rgba);
    }

    FILE* out = fopen(output_spk_path.c_str(), "wb");
    if (!out)
    {
        printf("Failed open output spk: %s\n", output_spk_path.c_str());
        return 1;
    }

    // 文件头：帧数 + 整包偏移标志
    uint32_t total = static_cast<uint32_t>(img_count);
    fwrite(&total, 4, 1, out);
    uint8_t flag = use_offset ? 1 : 0;
    fwrite(&flag, 1, 1, out);

    // 条目：按标志二选一
    if (use_offset)
    {
        std::vector<SpriteEntryOff> ent(img_count);
        for (int i = 0; i < img_count; ++i)
            ent[i] = { ws[i], hs[i], ox[i], oy[i] };
        fwrite(ent.data(), sizeof(SpriteEntryOff), img_count, out);
    }
    else
    {
        std::vector<SpriteEntryPlain> ent(img_count);
        for (int i = 0; i < img_count; ++i)
            ent[i] = { ws[i], hs[i] };
        fwrite(ent.data(), sizeof(SpriteEntryPlain), img_count, out);
    }

    // 像素数据顺序写入
    for (int i = 0; i < img_count; ++i)
        fwrite(bufs[i].data(), 1, bufs[i].size(), out);

    fclose(out);
    printf("Pack finished, output %s (use_offset=%d)\n", output_spk_path.c_str(), use_offset);
    return 0;
}
