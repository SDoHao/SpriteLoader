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

// ===================== 追加（append）相关 =====================

// 待追加的一帧：解码后的 RGBA + 宽高 + 偏移
struct NewFrame {
    std::vector<uint8_t> rgba;
    uint32_t w = 0;
    uint32_t h = 0;
    int32_t ox = 0;
    int32_t oy = 0;
};

// 旧包单条目
struct SpkEntry {
    uint32_t w = 0;
    uint32_t h = 0;
    int32_t ox = 0;
    int32_t oy = 0;
};

// 旧包解析结果：条目表 + 像素区布局（旧像素是否入内存由追加模式决定）
struct SpkInfo {
    uint32_t total = 0;
    bool use_offset = false;
    uint32_t entry_size = 0;          // 16=带偏移，8=无偏移
    std::vector<SpkEntry> entries;
    size_t pixel_start = 0;            // 旧像素区起始偏移
    size_t pixel_size = 0;            // 旧像素区字节总数
};

/**
 * @brief 解析旧 spk 包头与条目表，推算像素区布局（不把旧像素读入内存）
 * @param spk_path 旧 spk 路径
 * @param info 输出解析结果
 * @param err 失败时的错误描述
 * @return true 成功，false 失败
 */
bool parse_spk(const std::string& spk_path, SpkInfo& info, std::string& err);

/**
 * @brief 向已有 spk 末尾追加新帧（旧帧条目/偏移/像素原样保留，不依赖旧 PNG 目录）
 * @param spk_path 旧 spk 路径，追加后直接覆盖
 * @param frames 待追加帧列表
 * @param stream true=文件级逐块搬运（省内存），false=整包读入内存重组
 * @param err 失败时的错误描述
 * @return 0 成功，非 0 失败
 */
int append_to_spk(const std::string& spk_path,
                  std::vector<NewFrame>& frames,
                  bool stream,
                  std::string& err);

/**
 * @brief 解码单张 PNG 为新帧（偏移由调用方按旧包标志决定）
 */
bool decode_png_file(const std::string& png_path, NewFrame& fr, std::string& err);

/**
 * @brief 扫描目录内数字 PNG 自然排序解码；use_offset 时读 pos.txt 对齐，不足补 0,0
 */
bool collect_frames_from_dir(const std::string& dir, bool use_offset,
                              std::vector<NewFrame>& frames, std::string& err);

#endif
