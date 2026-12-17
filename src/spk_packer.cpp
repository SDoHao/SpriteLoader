#include "spk_packer.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string>
#include <algorithm>
#include <utility>
#include <filesystem>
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

// ===================== 追加（append）实现 =====================

static size_t pixel_bytes_total(const SpkInfo& info)
{
    size_t s = 0;
    for (const auto& e : info.entries) s += (size_t)e.w * e.h * 4;
    return s;
}

bool parse_spk(const std::string& spk_path, SpkInfo& info, std::string& err)
{
    FILE* f = fopen(spk_path.c_str(), "rb");
    if (!f) { err = "cannot open spk: " + spk_path; return false; }

    fseek(f, 0, SEEK_END);
    long file_size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (file_size < 5) { fclose(f); err = "spk too small: " + spk_path; return false; }

    uint32_t total = 0;
    uint8_t flag = 0;
    if (fread(&total, 4, 1, f) != 1) { fclose(f); err = "read total failed"; return false; }
    if (fread(&flag, 1, 1, f) != 1) { fclose(f); err = "read flag failed"; return false; }

    info.total = total;
    info.use_offset = flag != 0;
    info.entry_size = info.use_offset ? sizeof(SpriteEntryOff) : sizeof(SpriteEntryPlain);
    info.pixel_start = 5 + (size_t)total * info.entry_size;
    if (info.pixel_start > (size_t)file_size) { fclose(f); err = "spk header/entries overflow"; return false; }

    info.entries.resize(total);
    if (info.use_offset)
    {
        for (uint32_t i = 0; i < total; ++i)
        {
            SpriteEntryOff e;
            if (fread(&e, sizeof(e), 1, f) != 1) { fclose(f); err = "read entry off failed"; return false; }
            info.entries[i] = { e.width, e.height, e.off_x, e.off_y };
        }
    }
    else
    {
        for (uint32_t i = 0; i < total; ++i)
        {
            SpriteEntryPlain e;
            if (fread(&e, sizeof(e), 1, f) != 1) { fclose(f); err = "read entry plain failed"; return false; }
            info.entries[i] = { e.width, e.height, 0, 0 };
        }
    }

    info.pixel_size = (size_t)file_size - info.pixel_start;
    fclose(f);
    return true;
}

bool decode_png_file(const std::string& path, NewFrame& fr, std::string& err)
{
    size_t png_len = 0;
    uint8_t* raw = read_file(path.c_str(), &png_len);
    if (!raw) { err = "cannot open png: " + path; return false; }

    uint32_t w = 0, h = 0;
    unsigned d_err = lodepng::decode(fr.rgba, w, h, raw, png_len);
    free(raw);
    if (d_err != 0) { err = "decode png failed: " + path; return false; }
    fr.w = w;
    fr.h = h;
    return true;
}

bool collect_frames_from_dir(const std::string& dir, bool use_offset,
                             std::vector<NewFrame>& frames, std::string& err)
{
    file_manager fm;
    std::vector<std::string> png_files;
    for (const auto& entry : fm.listDirectory(dir))
    {
        if (!entry.isDirectory && endsWithPng(entry.name)) png_files.push_back(entry.name);
    }
    std::sort(png_files.begin(), png_files.end(), comparePngName);

    if (png_files.empty()) { err = "no png files in " + dir; return false; }

    auto pos_list = use_offset ? load_pos_list(dir, (int)png_files.size())
                               : std::vector<std::pair<int32_t, int32_t>>(png_files.size(), { 0, 0 });

    frames.clear();
    for (size_t i = 0; i < png_files.size(); ++i)
    {
        NewFrame fr;
        std::string full = combinePath(dir, png_files[i]);
        if (!decode_png_file(full, fr, err)) return false;
        fr.ox = pos_list[i].first;
        fr.oy = pos_list[i].second;
        frames.push_back(std::move(fr));
    }
    return true;
}

static bool backup_file(const std::string& src, std::string& err)
{
    std::string bak = src + ".bak";
    std::error_code ec;
    std::filesystem::copy_file(src, bak, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) { err = "backup failed: " + ec.message(); return false; }
    return true;
}

static bool verify_spk(const std::string& path, uint32_t expect_total, std::string& err)
{
    SpkInfo info;
    if (!parse_spk(path, info, err)) return false;
    if (info.total != expect_total)
    {
        err = "total mismatch: expect " + std::to_string(expect_total)
            + " got " + std::to_string(info.total);
        return false;
    }
    if (info.pixel_size != pixel_bytes_total(info)) { err = "pixel size mismatch"; return false; }
    return true;
}

// mem 模式：旧包条目 + 像素整包入内存，重组后写临时文件，校验通过再替换
static bool append_mem(const std::string& spk_path, const SpkInfo& info,
                       const std::vector<NewFrame>& frames, std::string& err)
{
    std::vector<uint8_t> old_pix(info.pixel_size);
    FILE* f = fopen(spk_path.c_str(), "rb");
    if (!f) { err = "cannot open spk: " + spk_path; return false; }
    if (info.pixel_size > 0)
    {
        if (fread(old_pix.data(), 1, info.pixel_size, f) != info.pixel_size)
        { fclose(f); err = "read old pixels failed"; return false; }
    }
    fclose(f);

    uint32_t new_total = info.total + (uint32_t)frames.size();
    std::string tmp = spk_path + ".tmp";
    FILE* out = fopen(tmp.c_str(), "wb");
    if (!out) { err = "cannot open tmp: " + tmp; return false; }

    fwrite(&new_total, 4, 1, out);
    uint8_t flag = info.use_offset ? 1 : 0;
    fwrite(&flag, 1, 1, out);

    // 旧条目
    if (info.use_offset)
    {
        std::vector<SpriteEntryOff> ent(info.total);
        for (uint32_t i = 0; i < info.total; ++i)
            ent[i] = { info.entries[i].w, info.entries[i].h, info.entries[i].ox, info.entries[i].oy };
        fwrite(ent.data(), sizeof(SpriteEntryOff), info.total, out);
    }
    else
    {
        std::vector<SpriteEntryPlain> ent(info.total);
        for (uint32_t i = 0; i < info.total; ++i)
            ent[i] = { info.entries[i].w, info.entries[i].h };
        fwrite(ent.data(), sizeof(SpriteEntryPlain), info.total, out);
    }
    // 新条目
    if (info.use_offset)
    {
        std::vector<SpriteEntryOff> ent(frames.size());
        for (size_t i = 0; i < frames.size(); ++i)
            ent[i] = { frames[i].w, frames[i].h, frames[i].ox, frames[i].oy };
        fwrite(ent.data(), sizeof(SpriteEntryOff), frames.size(), out);
    }
    else
    {
        std::vector<SpriteEntryPlain> ent(frames.size());
        for (size_t i = 0; i < frames.size(); ++i)
            ent[i] = { frames[i].w, frames[i].h };
        fwrite(ent.data(), sizeof(SpriteEntryPlain), frames.size(), out);
    }

    // 旧像素 + 新像素
    if (info.pixel_size > 0) fwrite(old_pix.data(), 1, info.pixel_size, out);
    for (const auto& fr : frames) fwrite(fr.rgba.data(), 1, fr.rgba.size(), out);
    fclose(out);

    if (!verify_spk(tmp, new_total, err)) { std::filesystem::remove(tmp); return false; }

    std::error_code ec;
    std::filesystem::rename(tmp, spk_path, ec);
    if (ec) { err = "replace failed: " + ec.message(); std::filesystem::remove(tmp); return false; }
    return true;
}

// stream 模式：旧像素不进内存，1MB 缓冲从尾往前整块后移 delta
static bool append_stream(const std::string& spk_path, const SpkInfo& info,
                          const std::vector<NewFrame>& frames, std::string& err)
{
    const size_t BUF = 1 << 20;
    size_t delta = frames.size() * info.entry_size;

    FILE* f = fopen(spk_path.c_str(), "rb+");
    if (!f) { err = "cannot open spk: " + spk_path; return false; }

    size_t src0 = info.pixel_start;
    size_t S = info.pixel_start + info.pixel_size;
    std::vector<uint8_t> buf(BUF);

    size_t remain = info.pixel_size;
    size_t pos = S;
    while (remain > 0)
    {
        size_t chunk = std::min(BUF, remain);
        fseek(f, (long)(pos - chunk), SEEK_SET);
        if (fread(buf.data(), 1, chunk, f) != chunk) { fclose(f); err = "stream read old pixels failed"; return false; }
        fseek(f, (long)(pos - chunk + delta), SEEK_SET);
        if (fwrite(buf.data(), 1, chunk, f) != chunk) { fclose(f); err = "stream write old pixels failed"; return false; }
        pos -= chunk;
        remain -= chunk;
    }

    // 新条目写到旧条目区尾部
    fseek(f, (long)src0, SEEK_SET);
    if (info.use_offset)
    {
        std::vector<SpriteEntryOff> ent(frames.size());
        for (size_t i = 0; i < frames.size(); ++i)
            ent[i] = { frames[i].w, frames[i].h, frames[i].ox, frames[i].oy };
        fwrite(ent.data(), sizeof(SpriteEntryOff), frames.size(), f);
    }
    else
    {
        std::vector<SpriteEntryPlain> ent(frames.size());
        for (size_t i = 0; i < frames.size(); ++i)
            ent[i] = { frames[i].w, frames[i].h };
        fwrite(ent.data(), sizeof(SpriteEntryPlain), frames.size(), f);
    }

    // 新像素写到后移后旧像素的末尾
    fseek(f, (long)(S + delta), SEEK_SET);
    for (const auto& fr : frames) fwrite(fr.rgba.data(), 1, fr.rgba.size(), f);

    // 更新头 total（flag 不变）
    uint32_t new_total = info.total + (uint32_t)frames.size();
    fseek(f, 0, SEEK_SET);
    fwrite(&new_total, 4, 1, f);
    fclose(f);

    if (!verify_spk(spk_path, new_total, err))
    {
        // 校验失败：从 .bak 回滚
        std::error_code ec;
        std::filesystem::copy_file(spk_path + ".bak", spk_path,
            std::filesystem::copy_options::overwrite_existing, ec);
        return false;
    }
    return true;
}

int append_to_spk(const std::string& spk_path,
                  std::vector<NewFrame>& frames,
                  bool stream,
                  std::string& err)
{
    if (frames.empty()) { err = "no frames to append"; return 1; }

    SpkInfo info;
    if (!parse_spk(spk_path, info, err)) return 1;

    // 无偏移包：新帧偏移强制 0,0
    if (!info.use_offset)
        for (auto& fr : frames) { fr.ox = 0; fr.oy = 0; }

    if (!backup_file(spk_path, err)) return 1;

    bool ok = stream ? append_stream(spk_path, info, frames, err)
                     : append_mem(spk_path, info, frames, err);
    if (!ok) return 1;

    printf("Append finished: %s, %u -> %u (%s)\n", spk_path.c_str(), info.total,
           info.total + (uint32_t)frames.size(), stream ? "stream" : "mem");
    return 0;
}
