// Real app icon extraction, WIC custom image loading, 2x2 composite/solid/image
// tile rendering, and click-through layered 4-icon drag preview pill.
// Included inside taskbar-group-extension.wh.cpp anonymous namespace.

struct RgbaImage {
    int width{};
    int height{};
    std::vector<std::uint8_t> bgra;  // Premultiplied BGRA (4 bytes per pixel)

    bool Valid() const noexcept {
        return width > 0 && height > 0 &&
            bgra.size() == static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u;
    }
};

RgbaImage MakeBlankImage(int w, int h) {
    RgbaImage img;
    img.width = w;
    img.height = h;
    img.bgra.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u, 0);
    return img;
}

void BlendPbgraPixel(RgbaImage& dst, int x, int y,
                     std::uint8_t sb, std::uint8_t sg, std::uint8_t sr, std::uint8_t sa) {
    if (x < 0 || y < 0 || x >= dst.width || y >= dst.height || sa == 0) {
        return;
    }
    const std::size_t idx = (static_cast<std::size_t>(y) * static_cast<std::size_t>(dst.width) +
        static_cast<std::size_t>(x)) * 4u;
    const unsigned inv_a = 255u - sa;
    dst.bgra[idx + 0] = static_cast<std::uint8_t>(std::min(255u, sb + (dst.bgra[idx + 0] * inv_a + 127u) / 255u));
    dst.bgra[idx + 1] = static_cast<std::uint8_t>(std::min(255u, sg + (dst.bgra[idx + 1] * inv_a + 127u) / 255u));
    dst.bgra[idx + 2] = static_cast<std::uint8_t>(std::min(255u, sr + (dst.bgra[idx + 2] * inv_a + 127u) / 255u));
    dst.bgra[idx + 3] = static_cast<std::uint8_t>(std::min(255u, sa + (dst.bgra[idx + 3] * inv_a + 127u) / 255u));
}

float RoundedRectSdf(float px, float py, float rx, float ry, float rw, float rh, float radius) {
    const float cx = rx + rw * 0.5f;
    const float cy = ry + rh * 0.5f;
    const float r = std::clamp(radius, 0.0f, std::min(rw, rh) * 0.5f);
    const float hx = rw * 0.5f - r;
    const float hy = rh * 0.5f - r;
    const float dx = std::fabs(px - cx) - hx;
    const float dy = std::fabs(py - cy) - hy;
    const float ox = std::max(dx, 0.0f);
    const float oy = std::max(dy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(dx, dy), 0.0f) - r;
}

void FillRoundedRect(RgbaImage& dst, float rx, float ry, float rw, float rh, float radius,
                     std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
    const int x0 = std::max(0, static_cast<int>(std::floor(rx - 1.5f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(ry - 1.5f)));
    const int x1 = std::min(dst.width - 1, static_cast<int>(std::ceil(rx + rw + 1.5f)));
    const int y1 = std::min(dst.height - 1, static_cast<int>(std::ceil(ry + rh + 1.5f)));
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const float d = RoundedRectSdf(x + 0.5f, y + 0.5f, rx, ry, rw, rh, radius);
            const float cov = std::clamp(0.5f - d, 0.0f, 1.0f);
            if (cov <= 0.0f) continue;
            const auto sa = static_cast<std::uint8_t>(std::lround(a * cov));
            const auto sr = static_cast<std::uint8_t>((static_cast<unsigned>(r) * sa + 127u) / 255u);
            const auto sg = static_cast<std::uint8_t>((static_cast<unsigned>(g) * sa + 127u) / 255u);
            const auto sb = static_cast<std::uint8_t>((static_cast<unsigned>(b) * sa + 127u) / 255u);
            BlendPbgraPixel(dst, x, y, sb, sg, sr, sa);
        }
    }
}

void StrokeRoundedRect(RgbaImage& dst, float rx, float ry, float rw, float rh, float radius,
                       float thickness, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
    const int x0 = std::max(0, static_cast<int>(std::floor(rx - 1.5f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(ry - 1.5f)));
    const int x1 = std::min(dst.width - 1, static_cast<int>(std::ceil(rx + rw + 1.5f)));
    const int y1 = std::min(dst.height - 1, static_cast<int>(std::ceil(ry + rh + 1.5f)));
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const float d_out = RoundedRectSdf(x + 0.5f, y + 0.5f, rx, ry, rw, rh, radius);
            const float d_in = RoundedRectSdf(x + 0.5f, y + 0.5f,
                rx + thickness, ry + thickness,
                std::max(0.0f, rw - 2.0f * thickness), std::max(0.0f, rh - 2.0f * thickness),
                std::max(0.0f, radius - thickness));
            const float cov_out = std::clamp(0.5f - d_out, 0.0f, 1.0f);
            const float cov_in = std::clamp(0.5f - d_in, 0.0f, 1.0f);
            const float cov = std::clamp(cov_out - cov_in, 0.0f, 1.0f);
            if (cov <= 0.0f) continue;
            const auto sa = static_cast<std::uint8_t>(std::lround(a * cov));
            const auto sr = static_cast<std::uint8_t>((static_cast<unsigned>(r) * sa + 127u) / 255u);
            const auto sg = static_cast<std::uint8_t>((static_cast<unsigned>(g) * sa + 127u) / 255u);
            const auto sb = static_cast<std::uint8_t>((static_cast<unsigned>(b) * sa + 127u) / 255u);
            BlendPbgraPixel(dst, x, y, sb, sg, sr, sa);
        }
    }
}

void BlitScaledPbgra(RgbaImage& dst, const RgbaImage& src,
                     int dx, int dy, int dw, int dh, float clip_radius = 0.0f) {
    if (!src.Valid() || dw <= 0 || dh <= 0) {
        return;
    }
    const float sx_scale = static_cast<float>(src.width) / static_cast<float>(dw);
    const float sy_scale = static_cast<float>(src.height) / static_cast<float>(dh);
    for (int y = 0; y < dh; ++y) {
        const int py = dy + y;
        if (py < 0 || py >= dst.height) continue;
        const float sy0 = y * sy_scale;
        const float sy1 = std::min(static_cast<float>(src.height), (y + 1) * sy_scale);
        const int iy0 = std::clamp(static_cast<int>(std::floor(sy0)), 0, src.height - 1);
        const int iy1 = std::clamp(static_cast<int>(std::ceil(sy1)) - 1, iy0, src.height - 1);
        for (int x = 0; x < dw; ++x) {
            const int px = dx + x;
            if (px < 0 || px >= dst.width) continue;
            float mask = 1.0f;
            if (clip_radius > 0.0f) {
                const float d = RoundedRectSdf(x + 0.5f, y + 0.5f, 0.0f, 0.0f,
                    static_cast<float>(dw), static_cast<float>(dh), clip_radius);
                mask = std::clamp(0.5f - d, 0.0f, 1.0f);
                if (mask <= 0.0f) continue;
            }
            const float sx0 = x * sx_scale;
            const float sx1 = std::min(static_cast<float>(src.width), (x + 1) * sx_scale);
            const int ix0 = std::clamp(static_cast<int>(std::floor(sx0)), 0, src.width - 1);
            const int ix1 = std::clamp(static_cast<int>(std::ceil(sx1)) - 1, ix0, src.width - 1);
            float sum_b = 0.0f, sum_g = 0.0f, sum_r = 0.0f, sum_a = 0.0f, sum_w = 0.0f;
            for (int sy = iy0; sy <= iy1; ++sy) {
                const float wy = std::min(sy1, static_cast<float>(sy + 1)) - std::max(sy0, static_cast<float>(sy));
                if (wy <= 0.0f) continue;
                for (int sx = ix0; sx <= ix1; ++sx) {
                    const float wx = std::min(sx1, static_cast<float>(sx + 1)) - std::max(sx0, static_cast<float>(sx));
                    if (wx <= 0.0f) continue;
                    const float w = wx * wy;
                    const std::size_t si = (static_cast<std::size_t>(sy) * static_cast<std::size_t>(src.width) +
                        static_cast<std::size_t>(sx)) * 4u;
                    sum_b += src.bgra[si + 0] * w;
                    sum_g += src.bgra[si + 1] * w;
                    sum_r += src.bgra[si + 2] * w;
                    sum_a += src.bgra[si + 3] * w;
                    sum_w += w;
                }
            }
            if (sum_w <= 0.0f) continue;
            const float inv = mask / sum_w;
            BlendPbgraPixel(dst, px, py,
                static_cast<std::uint8_t>(std::clamp(std::lround(sum_b * inv), 0l, 255l)),
                static_cast<std::uint8_t>(std::clamp(std::lround(sum_g * inv), 0l, 255l)),
                static_cast<std::uint8_t>(std::clamp(std::lround(sum_r * inv), 0l, 255l)),
                static_cast<std::uint8_t>(std::clamp(std::lround(sum_a * inv), 0l, 255l)));
        }
    }
}

bool ParseHexRgb(std::string_view hex, std::uint8_t& r, std::uint8_t& g, std::uint8_t& b) {
    if (hex.size() != 7 || hex[0] != '#') return false;
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
        if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
        return -1;
    };
    int vals[6];
    for (int i = 0; i < 6; ++i) {
        vals[i] = nibble(hex[static_cast<std::size_t>(i + 1)]);
        if (vals[i] < 0) return false;
    }
    r = static_cast<std::uint8_t>((vals[0] << 4) | vals[1]);
    g = static_cast<std::uint8_t>((vals[2] << 4) | vals[3]);
    b = static_cast<std::uint8_t>((vals[4] << 4) | vals[5]);
    return true;
}

std::wstring IconsDirectoryPath() {
    PWSTR local_app_data = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local_app_data)) || !local_app_data) {
        return {};
    }
    std::wstring path = std::wstring(local_app_data) + L"\\TaskbarGroupExtension\\icons";
    CoTaskMemFree(local_app_data);
    return path;
}

std::optional<RgbaImage> HBitmapToPbgra(HBITMAP hbmp) {
    if (!hbmp) return std::nullopt;
    BITMAP bm{};
    if (!GetObjectW(hbmp, sizeof(bm), &bm) || bm.bmWidth <= 0 || bm.bmHeight <= 0) {
        return std::nullopt;
    }
    RgbaImage img = MakeBlankImage(bm.bmWidth, bm.bmHeight);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = bm.bmWidth;
    bi.bmiHeader.biHeight = -bm.bmHeight;  // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    HDC hdc = GetDC(nullptr);
    if (!hdc) return std::nullopt;
    const int got = GetDIBits(hdc, hbmp, 0, static_cast<UINT>(bm.bmHeight), img.bgra.data(), &bi, DIB_RGB_COLORS);
    ReleaseDC(nullptr, hdc);
    if (got == 0) return std::nullopt;

    bool any_alpha = false;
    bool any_rgb = false;
    bool needs_premul = false;
    for (std::size_t i = 0; i < img.bgra.size(); i += 4) {
        const auto b = img.bgra[i + 0];
        const auto g = img.bgra[i + 1];
        const auto r = img.bgra[i + 2];
        const auto a = img.bgra[i + 3];
        if (a > 0) any_alpha = true;
        if (r > 0 || g > 0 || b > 0) any_rgb = true;
        if (r > a || g > a || b > a) needs_premul = true;
    }
    if (!any_alpha && !any_rgb) {
        return std::nullopt;
    }
    if (!any_alpha && any_rgb) {
        for (std::size_t i = 0; i < img.bgra.size(); i += 4) {
            if (img.bgra[i + 0] || img.bgra[i + 1] || img.bgra[i + 2]) {
                img.bgra[i + 3] = 255;
            }
        }
    } else if (needs_premul) {
        for (std::size_t i = 0; i < img.bgra.size(); i += 4) {
            const unsigned a = img.bgra[i + 3];
            img.bgra[i + 0] = static_cast<std::uint8_t>((img.bgra[i + 0] * a + 127u) / 255u);
            img.bgra[i + 1] = static_cast<std::uint8_t>((img.bgra[i + 1] * a + 127u) / 255u);
            img.bgra[i + 2] = static_cast<std::uint8_t>((img.bgra[i + 2] * a + 127u) / 255u);
        }
    }
    return img;
}

std::optional<RgbaImage> HIconToPbgra(HICON hicon, int size) {
    if (!hicon) return std::nullopt;
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = size;
    bi.bmiHeader.biHeight = -size;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP dib = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (!dc || !dib || !bits) {
        if (dib) DeleteObject(dib);
        if (dc) DeleteDC(dc);
        return std::nullopt;
    }
    std::memset(bits, 0, static_cast<std::size_t>(size) * static_cast<std::size_t>(size) * 4u);
    HGDIOBJ prev = SelectObject(dc, dib);
    DrawIconEx(dc, 0, 0, hicon, size, size, 0, nullptr, DI_NORMAL);
    SelectObject(dc, prev);
    auto img = HBitmapToPbgra(dib);
    DeleteObject(dib);
    DeleteDC(dc);
    return img;
}

std::optional<RgbaImage> ExtractAppIconRgbaOffUi(std::string_view aumid) {
    if (aumid.empty()) return std::nullopt;
    const std::wstring wide_aumid = Utf8ToWide(aumid);
    const std::wstring uri = L"shell:AppsFolder\\" + wide_aumid;
    IShellItemImageFactory* factory = nullptr;
    if (SUCCEEDED(SHCreateItemFromParsingName(uri.c_str(), nullptr, IID_PPV_ARGS(&factory))) && factory) {
        std::optional<RgbaImage> out;
        for (const int flags : {static_cast<int>(SIIGBF_RESIZETOFIT | SIIGBF_ICONONLY),
                                static_cast<int>(SIIGBF_RESIZETOFIT)}) {
            HBITMAP hbmp = nullptr;
            if (SUCCEEDED(factory->GetImage({48, 48}, flags, &hbmp)) && hbmp) {
                out = HBitmapToPbgra(hbmp);
                DeleteObject(hbmp);
                if (out && out->Valid()) break;
            }
        }
        factory->Release();
        if (out && out->Valid()) return out;
    }
    SHFILEINFOW sfi{};
    if (SHGetFileInfoW(wide_aumid.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON) && sfi.hIcon) {
        auto out = HIconToPbgra(sfi.hIcon, 48);
        DestroyIcon(sfi.hIcon);
        if (out && out->Valid()) return out;
    }
    return std::nullopt;
}

std::optional<RgbaImage> LoadImageFileWicOffUi(const std::wstring& full_path, int target_size = 64) {
    if (full_path.empty()) return std::nullopt;
    IWICImagingFactory* factory = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory))) || !factory) {
        return std::nullopt;
    }
    std::optional<RgbaImage> result;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;
    IWICBitmapClipper* clipper = nullptr;
    IWICBitmapScaler* scaler = nullptr;
    do {
        if (FAILED(factory->CreateDecoderFromFilename(full_path.c_str(), nullptr, GENERIC_READ,
                                                      WICDecodeMetadataCacheOnLoad, &decoder)) || !decoder) break;
        if (FAILED(decoder->GetFrame(0, &frame)) || !frame) break;
        UINT w = 0, h = 0;
        if (FAILED(frame->GetSize(&w, &h)) || w == 0 || h == 0 || w > 8192 || h > 8192) break;
        if (FAILED(factory->CreateFormatConverter(&converter)) || !converter) break;
        if (FAILED(converter->Initialize(frame, GUID_WICPixelFormat32bppPBGRA,
                                         WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) break;

        IWICBitmapSource* source = converter;
        if (w != h) {
            const UINT side = std::min(w, h);
            WICRect crop{
                static_cast<INT>((w - side) / 2),
                static_cast<INT>((h - side) / 2),
                static_cast<INT>(side),
                static_cast<INT>(side),
            };
            if (SUCCEEDED(factory->CreateBitmapClipper(&clipper)) && clipper &&
                SUCCEEDED(clipper->Initialize(converter, &crop))) {
                source = clipper;
            }
        }
        if (FAILED(factory->CreateBitmapScaler(&scaler)) || !scaler) break;
        if (FAILED(scaler->Initialize(source, static_cast<UINT>(target_size), static_cast<UINT>(target_size),
                                      WICBitmapInterpolationModeFant))) break;

        RgbaImage img = MakeBlankImage(target_size, target_size);
        const UINT stride = static_cast<UINT>(target_size) * 4u;
        if (SUCCEEDED(scaler->CopyPixels(nullptr, stride, static_cast<UINT>(img.bgra.size()), img.bgra.data()))) {
            result = std::move(img);
        }
    } while (false);

    if (scaler) scaler->Release();
    if (clipper) clipper->Release();
    if (converter) converter->Release();
    if (frame) frame->Release();
    if (decoder) decoder->Release();
    factory->Release();
    return result;
}

// Thread-safe icon cache + async STA loader work item.
std::mutex icon_cache_lock;
std::map<std::string, std::optional<RgbaImage>> icon_cache;
std::set<std::string> icon_in_flight;
std::vector<std::string> icon_load_queue;
PTP_WORK icon_load_work{};
std::atomic<bool> icon_picker_active{};

void PostIconRefreshToUi();

void CALLBACK IconLoadWorkCallback(PTP_CALLBACK_INSTANCE, PVOID, PTP_WORK) {
    const HRESULT com_hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool com_init = SUCCEEDED(com_hr);
    bool loaded_any = false;
    for (;;) {
        if (uninitializing || !running) break;
        std::string key;
        {
            const std::scoped_lock lock(icon_cache_lock);
            if (icon_load_queue.empty()) break;
            key = std::move(icon_load_queue.back());
            icon_load_queue.pop_back();
        }
        std::optional<RgbaImage> img;
        if (key.starts_with("app:")) {
            img = ExtractAppIconRgbaOffUi(std::string_view(key).substr(4));
        } else if (key.starts_with("img:")) {
            const std::wstring dir = IconsDirectoryPath();
            if (!dir.empty()) {
                img = LoadImageFileWicOffUi(dir + L"\\" + Utf8ToWide(std::string_view(key).substr(4)), 64);
            }
        }
        {
            const std::scoped_lock lock(icon_cache_lock);
            icon_cache[key] = std::move(img);
            icon_in_flight.erase(key);
        }
        loaded_any = true;
    }
    if (com_init) {
        CoUninitialize();
    }
    if (loaded_any && running && !uninitializing) {
        PostIconRefreshToUi();
    }
}

std::optional<RgbaImage> RequestCachedIcon(const std::string& cache_key) {
    if (cache_key.empty()) return std::nullopt;
    bool should_submit = false;
    {
        const std::scoped_lock lock(icon_cache_lock);
        if (const auto it = icon_cache.find(cache_key); it != icon_cache.end()) {
            return it->second;
        }
        if (icon_in_flight.insert(cache_key).second) {
            icon_load_queue.push_back(cache_key);
            should_submit = true;
        }
    }
    if (should_submit && icon_load_work && running && !uninitializing) {
        SubmitThreadpoolWork(icon_load_work);
    }
    return std::nullopt;
}

std::optional<RgbaImage> RequestAppIcon(std::string_view aumid) {
    if (aumid.empty()) return std::nullopt;
    return RequestCachedIcon("app:" + std::string(aumid));
}

std::optional<RgbaImage> RequestCustomIcon(std::string_view image_file) {
    if (image_file.empty()) return std::nullopt;
    return RequestCachedIcon("img:" + std::string(image_file));
}

// Renders a crisp 64x64 Windows 11 Start-folder style 2x2 composite group icon tile.
RgbaImage RenderCompositeGroupTile(const std::vector<std::optional<RgbaImage>>& member_icons, bool dark) {
    RgbaImage tile = MakeBlankImage(64, 64);
    if (dark) {
        FillRoundedRect(tile, 4.0f, 4.0f, 56.0f, 56.0f, 12.0f, 255, 255, 255, 24);
        StrokeRoundedRect(tile, 4.0f, 4.0f, 56.0f, 56.0f, 12.0f, 1.5f, 255, 255, 255, 42);
    } else {
        FillRoundedRect(tile, 4.0f, 4.0f, 56.0f, 56.0f, 12.0f, 255, 255, 255, 196);
        StrokeRoundedRect(tile, 4.0f, 4.0f, 56.0f, 56.0f, 12.0f, 1.5f, 0, 0, 0, 34);
    }

    if (member_icons.empty()) {
        // Minimal empty-folder 2x2 rounded-square glyph.
        const std::uint8_t cr = dark ? 255 : 0;
        const std::uint8_t cg = dark ? 255 : 0;
        const std::uint8_t cb = dark ? 255 : 0;
        const std::uint8_t ca = dark ? 115 : 88;
        constexpr int slots[4][2] = {{14, 14}, {36, 14}, {14, 36}, {36, 36}};
        for (const auto& s : slots) {
            StrokeRoundedRect(tile, static_cast<float>(s[0]), static_cast<float>(s[1]),
                14.0f, 14.0f, 4.0f, 2.0f, cr, cg, cb, ca);
        }
        return tile;
    }

    constexpr int coords[4][2] = {{9, 9}, {33, 9}, {9, 33}, {33, 33}};
    const std::size_t count = std::min<std::size_t>(4, member_icons.size());
    for (std::size_t i = 0; i < count; ++i) {
        if (member_icons[i] && member_icons[i]->Valid()) {
            BlitScaledPbgra(tile, *member_icons[i], coords[i][0], coords[i][1], 22, 22);
        } else {
            // Subtle placeholder tile while background icon load completes.
            FillRoundedRect(tile, static_cast<float>(coords[i][0] + 2), static_cast<float>(coords[i][1] + 2),
                18.0f, 18.0f, 5.0f, dark ? 255 : 0, dark ? 255 : 0, dark ? 255 : 0, dark ? 50 : 32);
        }
    }
    return tile;
}

RgbaImage RenderSolidBadgeTile(std::string_view hex_color, bool dark) {
    RgbaImage tile = MakeBlankImage(64, 64);
    std::uint8_t r = 0x00, g = 0x78, b = 0xD4;
    ParseHexRgb(hex_color, r, g, b);
    FillRoundedRect(tile, 6.0f, 6.0f, 52.0f, 52.0f, 12.0f, r, g, b, 255);
    StrokeRoundedRect(tile, 6.0f, 6.0f, 52.0f, 52.0f, 12.0f, 1.5f,
        255, 255, 255, dark ? 64 : 90);
    return tile;
}

RgbaImage RenderCustomImageTile(const RgbaImage& custom_img, bool dark) {
    RgbaImage tile = MakeBlankImage(64, 64);
    BlitScaledPbgra(tile, custom_img, 4, 4, 56, 56, 12.0f);
    StrokeRoundedRect(tile, 4.0f, 4.0f, 56.0f, 56.0f, 12.0f, 1.25f,
        dark ? 255 : 0, dark ? 255 : 0, dark ? 255 : 0, dark ? 44 : 28);
    return tile;
}

winrt::Windows::UI::Xaml::Media::Imaging::WriteableBitmap ToWriteableBitmap(const RgbaImage& img) {
    winrt::Windows::UI::Xaml::Media::Imaging::WriteableBitmap bmp(img.width, img.height);
    if (!img.Valid()) return bmp;
    try {
        auto buffer = bmp.PixelBuffer();
        auto access = buffer.as<::Windows::Storage::Streams::IBufferByteAccess>();
        std::uint8_t* dst = nullptr;
        if (SUCCEEDED(access->Buffer(&dst)) && dst) {
            std::memcpy(dst, img.bgra.data(), img.bgra.size());
        }
        bmp.Invalidate();
    } catch (...) {}
    return bmp;
}

// Native click-through layered Win32 popup window for the 4-icon floating drag preview pill.
struct DragPreviewPillWindow {
    static constexpr PCWSTR kClassName = L"TaskbarGroupExtDragPill";
    HWND hwnd{};
    bool class_registered{};
    std::string last_signature;
    int last_x{};
    int last_y{};

    bool EnsureCreated() {
        if (hwnd && IsWindow(hwnd)) return true;
        if (!class_registered) {
            WNDCLASSEXW wc{};
            wc.cbSize = sizeof(wc);
            wc.lpfnWndProc = DefWindowProcW;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.lpszClassName = kClassName;
            if (RegisterClassExW(&wc) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS) {
                class_registered = true;
            }
        }
        hwnd = CreateWindowExW(
            WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            kClassName, L"", WS_POPUP,
            0, 0, 1, 1,
            nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        return hwnd != nullptr;
    }

    void Show(int center_screen_x, int anchor_top_screen_y, float scale, bool dark,
              const std::vector<std::optional<RgbaImage>>& icons, const std::string& signature) {
        if (icons.empty() || !EnsureCreated()) {
            Hide();
            return;
        }
        const std::size_t count = std::min<std::size_t>(4, icons.size());
        const float s = std::clamp(scale, 1.0f, 3.0f);
        const int shadow = std::max(3, static_cast<int>(std::lround(4.0f * s)));
        const int icon_sz = std::max(14, static_cast<int>(std::lround(18.0f * s)));
        const int gap = std::max(4, static_cast<int>(std::lround(5.0f * s)));
        const int pad_x = std::max(7, static_cast<int>(std::lround(9.0f * s)));
        const int pad_y = std::max(4, static_cast<int>(std::lround(5.0f * s)));
        const int pill_w = pad_x * 2 + static_cast<int>(count) * icon_sz +
            static_cast<int>(count > 0 ? count - 1 : 0) * gap;
        const int pill_h = pad_y * 2 + icon_sz;
        const int total_w = pill_w + shadow * 2;
        const int total_h = pill_h + shadow * 2 + std::max(1, static_cast<int>(std::lround(2.0f * s)));

        // Position centered horizontally above the taskbar slot, straddling the top edge cleanly.
        int wx = center_screen_x - total_w / 2;
        int wy = anchor_top_screen_y - pill_h - shadow + static_cast<int>(std::lround(6.0f * s));
        POINT anchor_pt{center_screen_x, anchor_top_screen_y};
        if (HMONITOR mon = MonitorFromPoint(anchor_pt, MONITOR_DEFAULTTONEAREST)) {
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(mon, &mi)) {
                wx = std::clamp(wx, static_cast<int>(mi.rcMonitor.left),
                    std::max(static_cast<int>(mi.rcMonitor.left), static_cast<int>(mi.rcMonitor.right) - total_w));
                wy = std::max(static_cast<int>(mi.rcMonitor.top), wy);
            }
        }

        if (signature == last_signature && wx == last_x && wy == last_y && IsWindowVisible(hwnd)) {
            return;
        }

        RgbaImage canvas = MakeBlankImage(total_w, total_h);
        const float px = static_cast<float>(shadow);
        const float py = static_cast<float>(shadow);
        const float radius = static_cast<float>(pill_h) * 0.5f;

        // Soft 2-pass drop shadow
        FillRoundedRect(canvas, px - 1.0f, py + 2.0f * s, static_cast<float>(pill_w) + 2.0f,
            static_cast<float>(pill_h) + 1.0f, radius + 1.0f, 0, 0, 0, dark ? 56 : 24);
        FillRoundedRect(canvas, px, py + 1.0f * s, static_cast<float>(pill_w),
            static_cast<float>(pill_h), radius, 0, 0, 0, dark ? 72 : 34);

        // Fluent frosted pill body + 1px hairline border
        if (dark) {
            FillRoundedRect(canvas, px, py, static_cast<float>(pill_w), static_cast<float>(pill_h),
                radius, 44, 44, 44, 246);
            StrokeRoundedRect(canvas, px, py, static_cast<float>(pill_w), static_cast<float>(pill_h),
                radius, std::max(1.0f, s * 0.9f), 255, 255, 255, 46);
        } else {
            FillRoundedRect(canvas, px, py, static_cast<float>(pill_w), static_cast<float>(pill_h),
                radius, 252, 252, 252, 248);
            StrokeRoundedRect(canvas, px, py, static_cast<float>(pill_w), static_cast<float>(pill_h),
                radius, std::max(1.0f, s * 0.9f), 0, 0, 0, 42);
        }

        // Up to 4 crisp mini app icons side by side
        for (std::size_t i = 0; i < count; ++i) {
            const int ix = shadow + pad_x + static_cast<int>(i) * (icon_sz + gap);
            const int iy = shadow + pad_y;
            if (icons[i] && icons[i]->Valid()) {
                BlitScaledPbgra(canvas, *icons[i], ix, iy, icon_sz, icon_sz);
            } else {
                const float r_dot = static_cast<float>(icon_sz) * 0.42f;
                FillRoundedRect(canvas, static_cast<float>(ix + 1), static_cast<float>(iy + 1),
                    static_cast<float>(icon_sz - 2), static_cast<float>(icon_sz - 2), r_dot,
                    0x00, 0x78, 0xD4, 180);
            }
        }

        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = total_w;
        bi.bmiHeader.biHeight = -total_h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        HDC screen = GetDC(nullptr);
        HDC mem_dc = CreateCompatibleDC(screen);
        HBITMAP dib = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (mem_dc && dib && bits) {
            std::memcpy(bits, canvas.bgra.data(), canvas.bgra.size());
            HGDIOBJ prev = SelectObject(mem_dc, dib);
            POINT pt_pos{wx, wy};
            SIZE sz{total_w, total_h};
            POINT pt_src{0, 0};
            BLENDFUNCTION bf{};
            bf.BlendOp = AC_SRC_OVER;
            bf.SourceConstantAlpha = 255;
            bf.AlphaFormat = AC_SRC_ALPHA;
            UpdateLayeredWindow(hwnd, screen, &pt_pos, &sz, mem_dc, &pt_src, 0, &bf, ULW_ALPHA);
            ShowWindow(hwnd, SW_SHOWNOACTIVATE);
            SetWindowPos(hwnd, HWND_TOPMOST, wx, wy, total_w, total_h,
                SWP_NOACTIVATE | SWP_SHOWWINDOW);
            SelectObject(mem_dc, prev);
            last_signature = signature;
            last_x = wx;
            last_y = wy;
        }
        if (dib) DeleteObject(dib);
        if (mem_dc) DeleteDC(mem_dc);
        if (screen) ReleaseDC(nullptr, screen);
    }

    void Hide() {
        last_signature.clear();
        if (hwnd && IsWindow(hwnd) && IsWindowVisible(hwnd)) {
            ShowWindow(hwnd, SW_HIDE);
        }
    }

    void Destroy() {
        last_signature.clear();
        if (hwnd && IsWindow(hwnd)) {
            DestroyWindow(hwnd);
        }
        hwnd = nullptr;
        if (class_registered) {
            UnregisterClassW(kClassName, GetModuleHandleW(nullptr));
            class_registered = false;
        }
    }
};

struct CustomIconPickerArg {
    std::string group_id;
};

DWORD WINAPI PickCustomGroupIconThread(LPVOID param) {
    std::unique_ptr<CustomIconPickerArg> arg(static_cast<CustomIconPickerArg*>(param));
    struct Guard {
        ~Guard() { icon_picker_active = false; }
    } guard;
    if (!arg || uninitializing || !running) return 0;

    const HRESULT com_hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool com_init = SUCCEEDED(com_hr);
    IFileOpenDialog* dialog = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&dialog))) && dialog) {
        static constexpr COMDLG_FILTERSPEC filters[] = {
            {L"Image files (*.png;*.jpg;*.jpeg;*.ico;*.bmp;*.webp)", L"*.png;*.jpg;*.jpeg;*.ico;*.bmp;*.webp"},
        };
        dialog->SetFileTypes(1, filters);
        dialog->SetTitle(L"Select group icon image");
        DWORD opts = 0;
        if (SUCCEEDED(dialog->GetOptions(&opts))) {
            dialog->SetOptions(opts | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST);
        }
        if (SUCCEEDED(dialog->Show(nullptr))) {
            IShellItem* item = nullptr;
            if (SUCCEEDED(dialog->GetResult(&item)) && item) {
                PWSTR path = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                    std::wstring src_path(path);
                    CoTaskMemFree(path);
                    // Validate decodable image via WIC before importing into user icons storage.
                    if (auto decoded = LoadImageFileWicOffUi(src_path, 64); decoded && decoded->Valid()) {
                        std::wstring ext = L".png";
                        if (const auto dot = src_path.find_last_of(L'.'); dot != std::wstring::npos) {
                            std::wstring raw_ext = src_path.substr(dot);
                            if (raw_ext.size() >= 2 && raw_ext.size() <= 6) {
                                bool safe_ext = true;
                                for (std::size_t i = 1; i < raw_ext.size(); ++i) {
                                    wchar_t& c = raw_ext[i];
                                    if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
                                    if (!((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9'))) {
                                        safe_ext = false;
                                        break;
                                    }
                                }
                                if (safe_ext) ext = raw_ext;
                            }
                        }
                        const std::wstring icons_dir = IconsDirectoryPath();
                        if (!icons_dir.empty()) {
                            SHCreateDirectoryExW(nullptr, icons_dir.c_str(), nullptr);
                            const auto token = GenerateSettingsId();
                            const std::string suffix = token ? token->substr(0, 8) : "00000001";
                            const std::string basename = arg->group_id.substr(0, 12) + "_" + suffix + WideToUtf8(ext);
                            const std::wstring dst_path = icons_dir + L"\\" + Utf8ToWide(basename);
                            if (CopyFileW(src_path.c_str(), dst_path.c_str(), FALSE)) {
                                {
                                    const std::scoped_lock lock(icon_cache_lock);
                                    icon_cache["img:" + basename] = std::move(*decoded);
                                }
                                // Persist GroupIcon{image, "", basename} on current settings.
                                if (auto current = ReadCurrentUserSettings(); current) {
                                    if (auto next = SetGroupIcon(*current, arg->group_id,
                                                                 GroupIcon{GroupIconMode::image, "", basename}); next) {
                                        if (auto saved = WriteCurrentUserSettings(*next, current->revision); saved) {
                                            OutputDebugStringA("TGExt: persisted custom group image icon");
                                            PostSettingsReloadToUi(std::move(saved));
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                item->Release();
            }
        }
        dialog->Release();
    }
    if (com_init) {
        CoUninitialize();
    }
    return 0;
}

void LaunchCustomIconPicker(std::string group_id) {
    bool expected = false;
    if (!icon_picker_active.compare_exchange_strong(expected, true)) {
        return;
    }
    auto* arg = new CustomIconPickerArg{std::move(group_id)};
    HANDLE thread = CreateThread(nullptr, 0, PickCustomGroupIconThread, arg, 0, nullptr);
    if (thread) {
        CloseHandle(thread);
    } else {
        delete arg;
        icon_picker_active = false;
    }
}
