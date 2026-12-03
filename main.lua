local sprite = require("sprite_loader")
local spk_path = "sprites.spk"
local cache = {}
local spkLoader = {}
local pngLoadTime = 0
local spkLoadTime = 0
-- 整包偏移标志：由 SPK 头决定，true=套 232/328，false=偏移默认 0,0
local spkUseOffset = true

-- SPK加载，保留你原版逻辑，存入原始off_x/off_y
function spkLoader.loadAll(spkPath)
    if cache[spkPath] then
        return cache[spkPath]
    end
    local frameInfo = sprite.loadHeader(spkPath)
    spkUseOffset = frameInfo.use_offset ~= false
    local frameList = {}
    local f = love.filesystem.newFile(spkPath)
    f:open("r")
    print("SPK total frames: " .. frameInfo.count)
    for idx = 1, frameInfo.count do
        local item = frameInfo.list[idx]
        local w = item.w
        local h = item.h
        local size = item.size
        f:seek(item.offset)
        local rawRGBA = f:read(size)
        local imgData = love.image.newImageData(w, h, "rgba8", rawRGBA)
        local tex = love.graphics.newImage(imgData)
        local offX, offY
        if spkUseOffset then
            offX = 232 - item.off_x
            offY = 328 - item.off_y
        else
            -- 无偏移：锚点即左上角，不套 232/328
            offX = 0
            offY = 0
        end
        frameList[idx] = {
            tex = tex,
            off_x = offX,
            off_y = offY,
            w = w,
            h = h,
        }
    end
    f:close()
    cache[spkPath] = frameList
    return frameList
end
-- 加载pos.txt：每行仅 off_x off_y，只存x,y
local posList = {}
local function loadPosTxt()
    local start = love.timer.getTime()
    local f = love.filesystem.newFile("images/pos.txt")
    if not f then
        print("ERROR: cannot open pos.txt")
        return
    end
    for line in f:lines() do
        local trimLine = line:gsub("^%s+",""):gsub("%s+$","")
        if #trimLine>0 then
            local px, py = trimLine:match("(%d+)%s+(%d+)")
            if px and py then
                table.insert(posList, {
                    x = 232 - tonumber(px),
                    y = 328 - tonumber(py)
                })
            end
        end
    end
    f:close()
    local costMs = (love.timer.getTime() - start) * 1000
    print(string.format("pos.txt loaded lines: %d, time: %.2f ms",#posList, costMs))
end
-- 加载PNG原图 0.png ~ 241.png
local pngList = {}
local function loadPNGFrames()
    local start = love.timer.getTime()
    for i = 0, 241 do
        local name = "images/"..tostring(i) .. ".png"
        local ok, tex = pcall(love.graphics.newImage, name)
        if ok then
            pngList[i+1] = tex
        else
            print("WARN missing png: "..name)
        end
    end
    local costMs = (love.timer.getTime() - start) * 1000
    print(string.format("PNG loaded count: %d, time: %.2f ms",#pngList, costMs))
    pngLoadTime = costMs
end

local spkArr
local frame = 1
local timer = 0
function love.load()
    loadPNGFrames()

    local spkStart = love.timer.getTime()
    spkArr = spkLoader.loadAll(spk_path)
    local spkCostMs = (love.timer.getTime() - spkStart) *1000
    print(string.format("SPK loaded, time: %.2f ms", spkCostMs))
    spkLoadTime = spkCostMs

    if spkUseOffset then
        loadPosTxt()
    else
        print("use_offset=0: pos.txt skipped, PNG reference offset defaults to 0,0")
    end

    -- ========== load阶段一次性打印全部帧对比（只在启动打印一次） ==========
    print("\n===== ALL FRAME POS COMPARE =====")
    for i=1,242 do
        local s = spkArr[i]
        local px = posList[i] and posList[i].x or 0
        local py = posList[i] and posList[i].y or 0
        if s then
            print(string.format("frame %03d | POS: %d %d | SPK: %d %d", i, px, py, s.off_x, s.off_y))
        else
            print("frame "..i.." missing data")
        end
    end
    print("================================\n")
end

function love.update(dt)
    timer = timer + dt
    if(timer > 0.1)then
        frame = frame + 1
        if(frame > 242)then
            frame = 1
        end
        timer = 0
    end
end

function love.draw()
    -- 右上角打印加载耗时
    love.graphics.setColor(1,1,1)
    love.graphics.print(string.format("PNG Load: %.2f ms | SPK Load: %.2f ms", pngLoadTime, spkLoadTime), 50, 20)

    local pInfo = posList[frame]
    local pngTex = pngList[frame]
    local spkF = spkArr[frame]
    -- 左侧：原始PNG
    if pngTex then
        local px = pInfo and pInfo.x or 0
        local py = pInfo and pInfo.y or 0
        local drawX = 150
        local drawY = 200
        -- 绘制图片，锚点偏移：无偏移包时 px/py 兜底 0,0
        love.graphics.draw(pngTex, drawX, drawY, 0, 1,1, px, py)
        -- 包围盒
        local w = pngTex:getWidth()
        local h = pngTex:getHeight()
        local rectX = drawX - px
        local rectY = drawY - py
        love.graphics.setColor(0,1,0) --绿色框 PNG
        love.graphics.rectangle("line", rectX, rectY, w, h)
        -- 红色锚点圆点
        love.graphics.setColor(1,0,0)
        love.graphics.circle("fill", drawX, drawY,3)
        love.graphics.setColor(1,1,1)
        love.graphics.print(string.format("PNG frame %d | off_x=%d off_y=%d", frame, px, py), 50,250)
    end
    -- 右侧：SPK打包图
    if spkF then
        local drawX = 350
        local drawY = 200
        love.graphics.draw(spkF.tex, drawX, drawY, 0,1,1, spkF.off_x, spkF.off_y)
        --包围盒
        local rectX = drawX - spkF.off_x
        local rectY = drawY - spkF.off_y
        love.graphics.setColor(1,0,1) --紫色框 SPK
        love.graphics.rectangle("line", rectX, rectY, spkF.w, spkF.h)
        --红色锚点圆点
        love.graphics.setColor(1,0,0)
        love.graphics.circle("fill", drawX, drawY,3)
        love.graphics.setColor(1,1,1)
        love.graphics.print(string.format("SPK frame %d | off_x=%d off_y=%d", frame, spkF.off_x, spkF.off_y), 300,250)
    end
end
