#include "icon.h"
#include <windows.h>
#include <wincodec.h>
#include <stdio.h>

static void put(unsigned value, int count)
{
    while (count-- > 0)
    {
        putchar(value & 255);
        value >>= 8;
    }
}

// 直接编码原始 BGRA 像素。Windows 图像编码组件仅在构建图标时使用。
static bool writePng(IWICImagingFactory* factory, int size, unsigned ink)
{
    static unsigned pixels[256 * 256];
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
            pixels[y * size + x] = pixel(x, y, size, ink);

    IStream* stream = nullptr;
    IWICBitmapEncoder* encoder = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    HGLOBAL buffer = nullptr;
    STATSTG stat{};
    bool ok = SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &stream))
        && SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder))
        && SUCCEEDED(encoder->Initialize(stream, WICBitmapEncoderNoCache))
        && SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr))
        && SUCCEEDED(frame->Initialize(nullptr))
        && SUCCEEDED(frame->SetSize(size, size))
        && SUCCEEDED(frame->SetPixelFormat(&format))
        && IsEqualGUID(format, GUID_WICPixelFormat32bppBGRA)
        && SUCCEEDED(frame->WritePixels(size, size * 4, size * size * 4, (BYTE*)pixels))
        && SUCCEEDED(frame->Commit())
        && SUCCEEDED(encoder->Commit())
        && SUCCEEDED(stream->Stat(&stat, STATFLAG_NONAME))
        && SUCCEEDED(GetHGlobalFromStream(stream, &buffer));
    if (ok)
    {
        void* data = GlobalLock(buffer);
        ok = data && fwrite(data, 1, stat.cbSize.LowPart, stdout) == stat.cbSize.LowPart;
        if (data) GlobalUnlock(buffer);
    }
    if (frame) frame->Release();
    if (encoder) encoder->Release();
    if (stream) stream->Release();
    return ok;
}

static bool writeIcon(IWICImagingFactory* factory)
{
    const int sizes[] = {16, 20, 24, 32, 40, 48, 64, 128, 256};
    const int count = sizeof(sizes) / sizeof(int);
    put(0, 2);
    put(1, 2);
    put(count, 2);
    // PNG 长度取决于压缩结果，先为每个目录项留出 16 字节，再回填长度和偏移量。
    put(0, count * 16);
    for (int i = 0; i < count; ++i)
    {
        const int size = sizes[i];
        long start = ftell(stdout);
        if (start < 0 || !writePng(factory, size, 0x737880)) return false;
        long end = ftell(stdout);
        if (end <= start || fseek(stdout, 6 + i * 16, SEEK_SET)) return false;
        put(size, 1);
        put(size, 1);
        put(0, 2);
        put(1, 2);
        put(32, 2);
        put(end - start, 4);
        put(start, 4);
        if (fseek(stdout, end, SEEK_SET)) return false;
    }
    return !ferror(stdout);
}

int main()
{
    if (!freopen("app.ico", "wb", stdout)) return 1;
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 1;
    IWICImagingFactory* factory = nullptr;
    bool ok = SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr,
                        CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))
        && writeIcon(factory);
    if (factory) factory->Release();
    CoUninitialize();
    return fclose(stdout) || !ok;
}
