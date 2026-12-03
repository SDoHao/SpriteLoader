extern "C"
{
#include <lua.h>
#include <lauxlib.h>
}

#include <cstdio>
#include <cstdint>
#include <cstdlib>

// 和打包端严格一致的两套 pack1 条目
#pragma pack(push, 1)
struct EntryOff
{
    uint32_t width;
    uint32_t height;
    int32_t  off_x;
    int32_t  off_y;
};
struct EntryPlain
{
    uint32_t width;
    uint32_t height;
};
#pragma pack(pop)

static int l_loadHeader(lua_State* L)
{
    const char* path = luaL_checkstring(L, 1);
    FILE* f = fopen(path, "rb");
    if (!f)
    {
        return luaL_error(L, "cannot open spk file");
    }

    uint32_t total_img = 0;
    fread(&total_img, 4, 1, f);

    uint8_t flag = 0;
    fread(&flag, 1, 1, f);
    bool use_off = flag != 0;

    const size_t entry_size = use_off ? sizeof(EntryOff) : sizeof(EntryPlain);
    // 像素数据起始偏移：头(4+1) + 全部条目；后续按帧顺序累加
    uint64_t cur = 4 + 1 + (uint64_t)total_img * entry_size;

    lua_newtable(L);
    lua_pushinteger(L, total_img);
    lua_setfield(L, -2, "count");
    // 整包标志：顶层只存一份，不随每帧冗余
    lua_pushboolean(L, use_off);
    lua_setfield(L, -2, "use_offset");

    lua_newtable(L);
    for (uint32_t i = 0; i < total_img; ++i)
    {
        uint32_t w = 0, h = 0;
        int32_t ox = 0, oy = 0;
        if (use_off)
        {
            EntryOff e;
            fread(&e, sizeof(EntryOff), 1, f);
            w = e.width; h = e.height; ox = e.off_x; oy = e.off_y;
        }
        else
        {
            EntryPlain e;
            fread(&e, sizeof(EntryPlain), 1, f);
            w = e.width; h = e.height;
        }
        const uint64_t size = (uint64_t)w * h * 4;

        lua_newtable(L);
        lua_pushinteger(L, w);
        lua_setfield(L, -2, "w");
        lua_pushinteger(L, h);
        lua_setfield(L, -2, "h");
        lua_pushinteger(L, ox);
        lua_setfield(L, -2, "off_x");
        lua_pushinteger(L, oy);
        lua_setfield(L, -2, "off_y");
        lua_pushinteger(L, (lua_Integer)cur);
        lua_setfield(L, -2, "offset");
        lua_pushinteger(L, (lua_Integer)size);
        lua_setfield(L, -2, "size");
        lua_rawseti(L, -2, i + 1);

        cur += size;
    }
    lua_setfield(L, -2, "list");

    fclose(f);
    return 1;
}

static const luaL_Reg lib[] = {
    {"loadHeader", l_loadHeader},
    {NULL, NULL}
};

extern "C" int luaopen_sprite_loader(lua_State* L)
{
    luaL_register(L, "sprite_loader", lib);
    return 1;
}
