#ifndef SPK_PACKER_H
#define SPK_PACKER_H

#include <cstdint>
#include <string>
#include <algorithm>
#include <vector>
#include <regex>

inline bool comparePngName(const std::string& a, const std::string& b)
{
    static const std::regex reg(R"(^(\d+)\.png$)"); // 只编译一次
    std::smatch mA, mB;
    int numA = -1, numB = -1;
    if (std::regex_match(a, mA, reg)) numA = std::stoi(mA[1]);
    if (std::regex_match(b, mB, reg)) numB = std::stoi(mB[1]);
    return numA < numB;
}

// ===================== SPK B 精简格式 =====================
// 文件头: uint32 total, uint8 use_offset(1=有偏移, 0=无偏移)
// 条目按整包标志二选一；像素 RGBA8888 顺序存放，块长 = w*h*4。
// 不存 offset / data_size / format，读端顺序推算。
#pragma pack(push, 1)
// 有偏移条目：宽 高 + 两个偏移
struct SpriteEntryOff
{
    uint32_t width;
    uint32_t height;
    int32_t  off_x;
    int32_t  off_y;
};
// 无偏移条目：只存宽高
struct SpriteEntryPlain
{
    uint32_t width;
    uint32_t height;
};
#pragma pack(pop)

/**
 * @brief 扫描目录下所有 PNG，打包生成 spk 精灵包
 * @param input_dir 输入 PNG 所在目录
 * @param output_spk_path 输出 spk 文件路径
 * @param use_offset 是否带偏移量（读 pos.txt 并写入 off_x/off_y）
 * @return 0 成功，非 0 失败
 */
int pack_sprites_to_spk(const std::string& input_dir, const std::string& output_spk_path, bool use_offset);

/**
 * @brief 将 RGBA8888 像素数据保存为 PNG 文件
 * @param out_path 输出 png 完整路径
 * @param rgba 像素 buffer RGBA8888
 * @param w 宽度
 * @param h 高度
 * @return true 成功，false 失败
 */
bool save_png(const std::string& out_path, const std::vector<uint8_t>& rgba, uint32_t w, uint32_t h);

#endif
