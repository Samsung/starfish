/*
 * Copyright (c) 2019-present Samsung Electronics Co., Ltd
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2.1 of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Lesser General Public License for more details.
 *
 *  You should have received a copy of the GNU Lesser General Public
 *  License along with this library; if not, write to the Free Software
 *  Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301
 *  USA
 */
#include "StarfishConfig.h"
#include "ImageDecoder.h"

#if defined(PORT_IMAGEDECODER_BACKEND_MISC)

#if defined(PORT_CANVAS_BACKEND_CAIRO)
#define NEEDS_PREMULTIPLIED_ALPHA
#endif

#define PNG_SKIP_SETJMP_CHECK

#include "core/modules/canvas/image/NativeImageData.h"
#include "core/modules/canvas/Canvas.h"

#if defined(PORT_CANVAS_BACKEND_CAIRO)
#include <cairo.h>
#endif

#if defined(OS_WINDOWS)
#include <Wincodec.h>
#pragma comment(lib, "Ole32.lib")
#pragma comment(lib, "Windowscodecs.lib")
#else
#include <jpeglib.h>
#endif
#include <png.h>
#include <gif_lib.h>

#if (!defined(STARFISH_TIZEN_VERSION_5_0) &&                               \
     !defined(STARFISH_TIZEN_VERSION_5_5) && !defined(STARFISH_WINDOWS) && \
     !defined(STARFISH_ANDROID)) ||                                        \
    defined(USE_CUSTOM_WEBP)
#include <webp/decode.h>
#define STARFISH_ENABLE_WEBP
#endif

#define GIF_DISPOSE_SHIFT 2
#define GIF_TRANSPARENT_MASK 0x01
#define GIF_DISPOSE_MASK 0x07

namespace Starfish {

static bool isPNGFormat(const std::vector<char>& inputBuffer)
{
    unsigned char* data = (unsigned char*)inputBuffer.data();
    if (inputBuffer.size() > 4 && data[0] == 137 && data[1] == 80 &&
        data[2] == 78 && data[3] == 71) {
        return true;
    }
    return false;
}

static bool isJPGFormat(const std::vector<char>& inputBuffer)
{
    unsigned char* data = (unsigned char*)inputBuffer.data();
    if (inputBuffer.size() > 3 && data[0] == 255 && data[1] == 216 &&
        data[2] == 255) {
        return true;
    } else if (inputBuffer.size() > 10 && data[6] == 69 && data[7] == 120 &&
               data[8] == 105 && data[9] == 102) {
        return true;
    } else {
        return false;
    }
}

static bool isGIFFormat(const std::vector<char>& inputBuffer)
{
    unsigned char* data = (unsigned char*)inputBuffer.data();
    if (inputBuffer.size() > 3 && data[0] == 71 && data[1] == 73 &&
        data[2] == 70) {
        return true;
    } else {
        return false;
    }
}

#if defined(STARFISH_ENABLE_WEBP)
static bool isWebPFormat(const std::vector<char>& inputBuffer)
{
    unsigned char* data = (unsigned char*)inputBuffer.data();
    if (inputBuffer.size() > 4 && data[0] == 'R' && data[1] == 'I' &&
        data[2] == 'F' && data[3] == 'F') {
        return true;
    } else {
        return false;
    }
}
#endif

typedef struct {
    const unsigned char* mem;
    unsigned long int size;
    unsigned long int pos;
} READ_DATA;

static void readPNGFromBufferedInput(png_structp png, png_bytep data,
                                     png_size_t size)
{
    READ_DATA* readData = (READ_DATA*)png_get_io_ptr(png);

    if (size > readData->size - readData->pos) {
        png_error(png, "Read past end of data");
    }
    memcpy(data, readData->mem + readData->pos, size);
    readData->pos += size;
}

static ImageDecoder::DecodeResult decodePNG(
    const std::vector<char>& inputBuffer, bool needsDecoding,
    bool straightRGBA = false)
{
    READ_DATA readData;
    png_byte colorType;
    png_byte bitDepth;
    // volatile: assigned after setjmp() and read on the longjmp path.
    png_bytep* volatile rowPointers = nullptr;
    uint8_t* volatile pixels = nullptr;

    ImageDecoder::DecodeResult result;

    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr,
                                             nullptr, nullptr);

    if (!png) {
        return result;
    }

    png_infop info = png_create_info_struct(png);
    if (!info) {
        png_destroy_read_struct(&png, nullptr, nullptr);
        return result;
    }

    if (setjmp(png_jmpbuf(png))) {
        png_destroy_read_struct(&png, &info, nullptr);
        free(rowPointers);
        free(pixels);
        return ImageDecoder::DecodeResult();
    }

    readData.mem = (unsigned char*)inputBuffer.data();
    readData.size = inputBuffer.size();
    readData.pos = 0;
    png_set_read_fn(png, &readData, readPNGFromBufferedInput);

    png_read_info(png, info);

    result.m_width = png_get_image_width(png, info);
    result.m_height = png_get_image_height(png, info);
    // fail when image is extremely large, same limit as decodeJPG
    if (result.m_width >=
            static_cast<size_t>(std::numeric_limits<int16_t>::max()) ||
        result.m_height >=
            static_cast<size_t>(std::numeric_limits<int16_t>::max())) {
        png_destroy_read_struct(&png, &info, nullptr);
        return ImageDecoder::DecodeResult();
    }
    colorType = png_get_color_type(png, info);
    bitDepth = png_get_bit_depth(png, info);

    if (bitDepth == 16) {
        png_set_strip_16(png);
    }

    if (colorType == PNG_COLOR_TYPE_PALETTE) {
        png_set_palette_to_rgb(png);
    }

    if (colorType == PNG_COLOR_TYPE_GRAY && bitDepth < 8) {
        png_set_expand_gray_1_2_4_to_8(png);
    }

    if (png_get_valid(png, info, PNG_INFO_tRNS)) {
        png_set_tRNS_to_alpha(png);
    }

    if (colorType == PNG_COLOR_TYPE_RGB || colorType == PNG_COLOR_TYPE_GRAY ||
        colorType == PNG_COLOR_TYPE_PALETTE) {
        png_set_filler(png, 0xff, PNG_FILLER_AFTER);
    }

    if (colorType == PNG_COLOR_TYPE_GRAY ||
        colorType == PNG_COLOR_TYPE_GRAY_ALPHA) {
        png_set_gray_to_rgb(png);
    }
    if (!straightRGBA) {
        png_set_bgr(png);
    }
    png_read_update_info(png, info);

    png_uint_32 rowbytes = png_get_rowbytes(png, info);
    result.m_stride = rowbytes;
    if (needsDecoding) {
        rowPointers = (png_bytep*)malloc(sizeof(png_bytep) * result.m_height);
        pixels = (uint8_t*)malloc((size_t)rowbytes * result.m_height);
        result.m_buffer = pixels;
        if (!rowPointers || !result.m_buffer) {
            free(rowPointers);
            free(result.m_buffer);
            png_destroy_read_struct(&png, &info, nullptr);
            return ImageDecoder::DecodeResult();
        }
        for (png_uint_32 i = 0; i < (unsigned int)result.m_height; ++i) {
            rowPointers[i] = (png_bytep)result.m_buffer + (size_t)i * rowbytes;
        }

        png_read_image(png, rowPointers);
        png_read_end(png, nullptr);
#if defined(PORT_CANVAS_NEEDS_PREMULTIPLIED_ALPHA)
        if (!straightRGBA) {
            uint8_t* data = (uint8_t*)result.m_buffer;
            for (png_uint_32 y = 0; y < result.m_height; ++y) {
                for (png_uint_32 x = 0; x < rowbytes; x += 4) {
                    png_uint_32 idx = y * rowbytes + x;
                    uint32_t* tmp = (uint32_t*)(&(data[idx]));
                    *tmp = convertPixelAsPremultiplyAlpha(tmp);
                }
            }
        }
#endif
        free(rowPointers);
    }

    png_destroy_read_struct(&png, &info, nullptr);

    result.m_isSuccessful = true;
    return result;
}

#if !defined(OS_WINDOWS)
static void decodeJPG(jpeg_decompress_struct* dHandle,
                      ImageDecoder::DecodeResult& result,
                      const std::vector<char>& inputBuffer, bool needsDecoding,
                      uint32_t needsDownScaleImageResourceLargerThan)
{
    STARFISH_ASSERT(dHandle != nullptr);

    unsigned long dstSize = 0;
    jpeg_mem_src(dHandle, (unsigned char*)inputBuffer.data(),
                 inputBuffer.size());

    if (jpeg_read_header(dHandle, TRUE) != 1) {
        return;
    }

    dHandle->buffered_image = jpeg_has_multiple_scans(dHandle);
    jpeg_calc_output_dimensions(dHandle);

#ifdef PORT_PIXEL_ORDER_RGBA
    dHandle->out_color_space = JCS_EXT_RGBX;
#else
    dHandle->out_color_space = JCS_EXT_BGRX;
#endif
    dHandle->enable_2pass_quant = FALSE;
    dHandle->do_block_smoothing = TRUE;

    uint64_t wh = dHandle->image_width * dHandle->image_height;
    if (needsDownScaleImageResourceLargerThan &&
        wh >= needsDownScaleImageResourceLargerThan) {
        dHandle->scale_num = 1;
        dHandle->scale_denom = std::ceil(wh / (1920.0 * 1080.0));
        dHandle->mem->max_memory_to_use = 100 * 1024 * 1024;
        dHandle->two_pass_quantize = FALSE;
        dHandle->do_fancy_upsampling = FALSE;
#if JPEG_LIB_VERSION >= 80
        dHandle->block_size = 16;
#endif
        dHandle->dct_method = JDCT_IFAST;
        STARFISH_LOG_INFO(
            "Try to downscale large size image(width: %u, height: %u, "
            "scale_num: %u, scale_denom: %u)",
            dHandle->image_width, dHandle->image_height, dHandle->scale_num,
            dHandle->scale_denom);
    }

    if (jpeg_start_decompress(dHandle) != 1) {
        return;
    }

    // fail when image is extremely large
    if (dHandle->output_width >=
            static_cast<size_t>(std::numeric_limits<int16_t>::max()) ||
        dHandle->output_height >=
            static_cast<size_t>(std::numeric_limits<int16_t>::max())) {
        return;
    }

    result.m_width = dHandle->output_width;
    result.m_height = dHandle->output_height;
    result.m_stride = result.m_width * 4;

    if (!needsDecoding) {
        result.m_isSuccessful = true;
        return;
    }

    dstSize = result.m_stride * result.m_height;
    result.m_buffer = (uint8_t*)malloc(dstSize);
    STARFISH_RELEASE_ASSERT(result.m_buffer != nullptr);

    // progressive image mode
    if (dHandle->buffered_image) {
        int status;
        do {
            status = jpeg_consume_input(dHandle);
        } while ((status != JPEG_SUSPENDED) && (status != JPEG_REACHED_EOI));

        for (;;) {
            if (!dHandle->output_scanline) {
                int scan = dHandle->input_scan_number;
                if (!dHandle->output_scan_number && (scan > 1) &&
                    (status != JPEG_REACHED_EOI)) {
                    --scan;
                }

                if (!jpeg_start_output(dHandle, scan)) {
                    goto jpegDecodeFail;
                }
            }

            if (dHandle->output_scanline == 0xffffff) {
                dHandle->output_scanline = 0;
            }

            int width = dHandle->output_width;
            while (dHandle->output_scanline < dHandle->output_height) {
                int sourceY = dHandle->output_scanline;
                unsigned char* buffer_array[1];
                buffer_array[0] =
                    (unsigned char*)result.m_buffer + sourceY * result.m_stride;

                if (jpeg_read_scanlines(dHandle, buffer_array, 1) != 1) {
                    goto jpegDecodeFail;
                }
            }

            if (!dHandle->output_scanline) {
                dHandle->output_scanline = 0xffffff;
            }

            if (dHandle->output_scanline == dHandle->output_height) {
                if (!jpeg_finish_output(dHandle)) {
                    goto jpegDecodeFail;
                }

                if (jpeg_input_complete(dHandle) &&
                    (dHandle->input_scan_number ==
                     dHandle->output_scan_number)) {
                    break;
                }

                dHandle->output_scanline = 0;
            }
        }
    } else {
        unsigned char* buffer_array[1];
        while (dHandle->output_scanline < dHandle->output_height) {
            buffer_array[0] = (unsigned char*)result.m_buffer +
                              (dHandle->output_scanline) * result.m_stride;
            jpeg_read_scanlines(dHandle, buffer_array, 1);
        }
    }
    jpeg_finish_decompress(dHandle);
    result.m_isSuccessful = true;
    return;

jpegDecodeFail:
    free(result.m_buffer);
    result.m_buffer = nullptr;
    result.m_isSuccessful = false;
    jpeg_finish_decompress(dHandle);
    return;
}

struct custom_error_mgr {
    jpeg_error_mgr pub;
    jmp_buf setjmp_buffer;
};

typedef struct custom_error_mgr* custom_error_ptr;

static void jpeg_error_handle(j_common_ptr cinfo)
{
    custom_error_ptr c_err = (custom_error_ptr)cinfo->err;
    STARFISH_LOG_ERROR(
        "Error in jpeglib : %s ",
        c_err->pub.jpeg_message_table[c_err->pub.last_jpeg_message]);
    longjmp(c_err->setjmp_buffer, 1);
}

static void jpeg_message_handle(j_common_ptr cinfo, int msg_level)
{
    custom_error_ptr c_err = (custom_error_ptr)cinfo->err;
    if (msg_level < 0) {
        longjmp(c_err->setjmp_buffer, 1);
    }
}

static ImageDecoder::DecodeResult decodeJPG(
    const std::vector<char>& inputBuffer, bool needsDecoding,
    uint32_t needsDownScaleImageResourceLargerThan)
{
    ImageDecoder::DecodeResult result;

    jpeg_decompress_struct dHandle;
    custom_error_mgr jerr;

    dHandle.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = jpeg_error_handle;
    jerr.pub.emit_message = jpeg_message_handle;

    if (setjmp(jerr.setjmp_buffer)) {
        result.m_width = 0;
        result.m_height = 0;
        result.m_stride = 0;
        if (result.m_buffer) {
            free(result.m_buffer);
            result.m_buffer = NULL;
        }

        jpeg_destroy_decompress(&dHandle);
        result.m_isSuccessful = false;
        return result;
    }

    jpeg_create_decompress(&dHandle);

    decodeJPG(&dHandle, result, inputBuffer, needsDecoding,
              needsDownScaleImageResourceLargerThan);
    jpeg_destroy_decompress(&dHandle);
    return result;
}
#else
// https://stackoverflow.com/questions/45809347/how-to-decode-jpeg-using-win32
static ImageDecoder::DecodeResult decodeJPG(
    const std::vector<char>& inputBuffer, bool needsDecoding,
    uint32_t /*needsDownScaleImageResourceLargerThan*/)
{
    ImageDecoder::DecodeResult result;
    // IWICImagingFactory is a structure containing the function pointers of
    // the WIC API
    static IWICImagingFactory* IWICFactory = nullptr;
    if (IWICFactory == NULL) {
        auto ret = CoInitializeEx(NULL, COINIT_MULTITHREADED);
        if (ret == S_OK ||
            ret == S_FALSE) { // S_FALSE means COM already initialzed

        } else {
            return result;
        }

        if (CoCreateInstance(CLSID_WICImagingFactory, nullptr,
                             CLSCTX_INPROC_SERVER,
                             IID_PPV_ARGS(&IWICFactory)) != S_OK) {
            return result;
        }
    }

    IWICStream* Stream = nullptr;
    if (IWICFactory->CreateStream(&Stream) != S_OK) {
        return result;
    }

    if (Stream->InitializeFromMemory((unsigned char*)inputBuffer.data(),
                                     inputBuffer.size()) != S_OK) {
        return result;
    }

    IWICBitmapDecoder* BitmapDecoder = nullptr;
    if (IWICFactory->CreateDecoderFromStream(Stream, NULL,
                                             WICDecodeMetadataCacheOnDemand,
                                             &BitmapDecoder) != S_OK) {
        return result;
    }

    IWICBitmapFrameDecode* FrameDecode = nullptr;
    // frames apply mostly to GIFs and other animated media. JPEGs just have
    // a single frame.
    if (BitmapDecoder->GetFrame(0, &FrameDecode) != S_OK) {
        return result;
    }

    IWICFormatConverter* FormatConverter = nullptr;
    if (IWICFactory->CreateFormatConverter(&FormatConverter) != S_OK) {
        return result;
    }

    // this function does not do any actual decoding
    if (FormatConverter->Initialize(FrameDecode,
#ifdef PORT_PIXEL_ORDER_RGBA
                                    GUID_WICPixelFormat32bppRGBA,
#else
                                    GUID_WICPixelFormat32bppBGRA,
#endif
                                    WICBitmapDitherTypeNone, nullptr, 0.0f,
                                    WICBitmapPaletteTypeCustom) != S_OK) {
        return result;
    }

    IWICBitmap* Bitmap = nullptr;
    if (IWICFactory->CreateBitmapFromSource(
            FormatConverter, WICBitmapCacheOnDemand, &Bitmap) != S_OK) {
        return result;
    }

    unsigned int Width = 0, Height = 0;
    if (Bitmap->GetSize(&Width, &Height) != S_OK) {
        return result;
    }
    result.m_width = Width;
    result.m_height = Height;
    result.m_stride = Width * 4;

    if (needsDecoding) {
        WICRect Rect = { 0, 0, (int)Width, (int)Height };
        IWICBitmapLock* Lock = nullptr;
        // this is the function that does the actual decoding. seems like
        // they
        // defer the decoding until it's actually needed
        if (Bitmap->Lock(&Rect, WICBitmapLockRead, &Lock) != S_OK) {
            return result;
        }

        unsigned int PixelDataSize = 0;
        unsigned char* PixelData = nullptr;
        if (Lock->GetDataPointer(&PixelDataSize, &PixelData) != S_OK) {
            return result;
        }

        result.m_buffer = (unsigned char*)malloc(Width * Height * 4);
        STARFISH_RELEASE_ASSERT(result.m_buffer != nullptr);
        memcpy(result.m_buffer, PixelData, PixelDataSize);
        Lock->Release();
    }

    Stream->Release();
    BitmapDecoder->Release();
    FrameDecode->Release();
    FormatConverter->Release();
    Bitmap->Release();

    result.m_isSuccessful = true;
    return result;
}

#endif

static int gifRead(GifFileType* gft, NULLABLE GifByteType* data, int size)
{
    STARFISH_ASSERT(gft != nullptr);

    ImageDecoder::GifReadData* readData =
        (ImageDecoder::GifReadData*)gft->UserData;

    if (size > 0) {
        STARFISH_ASSERT(data != nullptr);

        unsigned uSize = (unsigned)size;
        if (readData->pos + uSize > readData->size) {
            size -= readData->pos + uSize - readData->size;
            if (size < 0) {
                size = 0;
            }
        }
        memcpy(data, (GifByteType*)readData->mem + readData->pos, size);
        readData->pos += size;
    }
    return size;
}

static void releaseGIFResource(GifFileType* gifFile,
                               NULLABLE GifRowType* screenBuffer,
                               unsigned int size)
{
    STARFISH_ASSERT(gifFile != nullptr);

    if (screenBuffer) {
        for (unsigned int i = 0; i < size; i++) {
            if (screenBuffer[i]) {
                free(screenBuffer[i]);
            }
        }
        free(screenBuffer);
    }
#ifdef GIF_LIB_VERSION
    DGifCloseFile(gifFile);
#elif GIFLIB_MAJOR >= 5 && GIFLIB_MINOR >= 1
    int errorCode = 0;
    DGifCloseFile(gifFile, &errorCode);
#else
    DGifCloseFile(gifFile);
#endif
}

static void setTargetPixel(GifByteType* pBuffer, GifColorType* colorMapEntry)
{
    if (pBuffer && colorMapEntry) {
        GifByteType* buffer = pBuffer;
#ifdef PORT_PIXEL_ORDER_RGBA
        *buffer++ = colorMapEntry->Red;
        *buffer++ = colorMapEntry->Green;
        *buffer++ = colorMapEntry->Blue;
        *buffer++ = 255;
#else
        *buffer++ = colorMapEntry->Blue;
        *buffer++ = colorMapEntry->Green;
        *buffer++ = colorMapEntry->Red;
        *buffer++ = 255;
#endif
    }
}

// The logical screen comes straight from the file (16-bit each), and GIF is
// decoded at full size (no scaleDownIfNeeds), so cap the canvas up front
// instead of letting a 65535x65535 header request ~20 GiB.
// shortcut: 8K pixel cap, raise when a supported panel exceeds 7680x4320.
static const size_t kMaxGIFScreenPixels = 7680 * 4320;

static bool isGIFScreenSizeAcceptable(size_t width, size_t height)
{
    return width != 0 && height != 0 && width * height <= kMaxGIFScreenPixels;
}

// Returns nullptr (nothing left allocated) when the row buffers do not fit;
// callers treat that as a failed decode rather than aborting the process.
static NULLABLE GifRowType* allocateTarget(int width, int height)
{
    GifRowType* buffer = (GifRowType*)calloc(height, sizeof(GifRowType));
    if (!buffer) {
        return nullptr;
    }
    unsigned long size = width * sizeof(GifPixelType);
    for (int i = 0; i < height; i++) {
        buffer[i] = (GifRowType)calloc(1, size);
        if (!buffer[i]) {
            for (int j = 0; j < i; j++) {
                free(buffer[j]);
            }
            free(buffer);
            return nullptr;
        }
    }
    return buffer;
}

struct GIFFrameRect {
    size_t left;
    size_t top;
    size_t width;
    size_t height;
};

// GIF89a places a frame (Image Descriptor) relative to the logical screen
// anywhere in a 16-bit space, and only the part on the screen is displayed.
// The row buffers and the RGBA canvas cover just the screen, so every write
// is clipped to this rectangle.
static GIFFrameRect visibleGIFFrameRect(const GifImageDesc& image,
                                        size_t screenWidth, size_t screenHeight)
{
    GIFFrameRect rect;
    rect.left = std::min<size_t>(image.Left, screenWidth);
    rect.top = std::min<size_t>(image.Top, screenHeight);
    rect.width = std::min<size_t>(image.Width, screenWidth - rect.left);
    rect.height = std::min<size_t>(image.Height, screenHeight - rect.top);
    return rect;
}

// Decodes the current frame into the screen rows, keeping its visible part.
// Rows off the screen are still decoded: the LZW stream has to be consumed
// in full to reach the next record.
static void readGIFFrame(GifFileType* gifFile, GifRowType* screen,
                         size_t screenWidth, size_t screenHeight)
{
    const GifImageDesc& image = gifFile->Image;
    const size_t width = image.Width;
    const size_t height = image.Height;
    if (!width || !height) {
        return;
    }
    const GIFFrameRect visible =
        visibleGIFFrameRect(image, screenWidth, screenHeight);
    // Holds rows that do not fit on the screen; allocated only for frames
    // that stick out of it.
    std::vector<GifPixelType> clippedRow;
    auto readRow = [&](size_t y) {
        const size_t screenRow = image.Top + y;
        if (screenRow < screenHeight && visible.width == width) {
            return DGifGetLine(gifFile, &screen[screenRow][visible.left],
                               width) == GIF_OK;
        }
        clippedRow.resize(width);
        if (DGifGetLine(gifFile, clippedRow.data(), width) != GIF_OK) {
            return false;
        }
        if (screenRow < screenHeight) {
            memcpy(&screen[screenRow][visible.left], clippedRow.data(),
                   visible.width);
        }
        return true;
    };

    if (image.Interlace) {
        static const size_t interlacedOffset[] = { 0, 4, 2, 1 };
        static const size_t interlacedJumps[] = { 8, 8, 4, 2 };
        for (size_t pass = 0; pass < 4; pass++) {
            for (size_t y = interlacedOffset[pass]; y < height;
                 y += interlacedJumps[pass]) {
                if (!readRow(y)) {
                    return;
                }
            }
        }
    } else {
        for (size_t y = 0; y < height; y++) {
            if (!readRow(y)) {
                return;
            }
        }
    }
}

static ImageDecoder::DecodeResult decodeGIF(
    const std::vector<char>& inputBuffer, bool needsDecoding)
{
    ImageDecoder::DecodeResult result;

    int extCode = 0;
    int errorCode = 0;
    unsigned int imageNum = 0;
    unsigned long size = 0;

    GifRecordType recordType = UNDEFINED_RECORD_TYPE;
    GifRowType* screenBuffer = nullptr;
    GifFileType* gifFile = nullptr;
    ColorMapObject* colorMap = nullptr;

    ImageDecoder::GifReadData readData;

    readData.mem = (void*)inputBuffer.data();
    readData.pos = 0;
    readData.size = inputBuffer.size();
#ifdef GIF_LIB_VERSION
    gifFile = DGifOpen(&readData, gifRead);
#else
    gifFile = DGifOpen(&readData, gifRead, &errorCode);
#endif
    if (!gifFile) {
        return result;
    }

    result.m_width = gifFile->SWidth;
    result.m_height = gifFile->SHeight;
    result.m_stride = result.m_width * 4;

    if (!isGIFScreenSizeAcceptable(result.m_width, result.m_height)) {
        releaseGIFResource(gifFile, nullptr, 0);
        return ImageDecoder::DecodeResult();
    }

    if (needsDecoding) {
        screenBuffer = allocateTarget(result.m_width, result.m_height);
        if (!screenBuffer) {
            releaseGIFResource(gifFile, nullptr, 0);
            return ImageDecoder::DecodeResult();
        }
        int transparentIndex = -1;
        do {
            DGifGetRecordType(gifFile, &recordType);
            switch (recordType) {
            case IMAGE_DESC_RECORD_TYPE:
                DGifGetImageDesc(gifFile);

                imageNum++;
                if (imageNum > 1) {
                    break;
                }
                readGIFFrame(gifFile, screenBuffer, result.m_width,
                             result.m_height);
                break;
            case EXTENSION_RECORD_TYPE: {
                GifByteType* extension = nullptr;
                DGifGetExtension(gifFile, &extCode, &extension);
                while (extension != nullptr && readData.pos < readData.size) {
                    if (extension[0] == 4) {
                        const int flags = extension[1];
                        if ((flags & 0x01)) {
                            transparentIndex = extension[4];
                        }
                    }
                    DGifGetExtensionNext(gifFile, &extension);
                }
            } break;
            case TERMINATE_RECORD_TYPE:
                break;
            default:
                break;
            }
        } while (recordType != TERMINATE_RECORD_TYPE &&
                 readData.pos < readData.size);

        if (imageNum > 1) {
            result.m_isAnimatedGIF = true;
        }

        colorMap = (gifFile->Image.ColorMap ? gifFile->Image.ColorMap
                                            : gifFile->SColorMap);

        if (colorMap == nullptr) {
            releaseGIFResource(gifFile, screenBuffer, result.m_height);
            return result;
        }

        // Convert GIF to RGBA
        GifRowType gifRow = nullptr;
        GifColorType* colorMapEntry = nullptr;
        GifByteType* buffer = nullptr;

        // Transparent pixels are skipped below, so start from all-zero.
        result.m_buffer = (uint8_t*)calloc(result.m_width * result.m_height, 4);
        if (!result.m_buffer) {
            releaseGIFResource(gifFile, screenBuffer, result.m_height);
            return ImageDecoder::DecodeResult();
        }
        buffer = (GifByteType*)result.m_buffer;
        for (unsigned long h = 0; h < result.m_height; h++) {
            gifRow = screenBuffer[h];
            for (unsigned long w = 0; w < result.m_width; w++) {
                // An index past a short color table has no color; leave the
                // pixel transparent instead of reading beyond the table.
                if (gifRow[w] != transparentIndex &&
                    gifRow[w] < colorMap->ColorCount) {
                    colorMapEntry = &colorMap->Colors[gifRow[w]];
                    setTargetPixel(buffer, colorMapEntry);
                }
                buffer = buffer + 4;
            }
        }
    }

    releaseGIFResource(gifFile, screenBuffer, result.m_height);

    result.m_isSuccessful = true;
    return result;
}

#if defined(STARFISH_ENABLE_WEBP)
static ImageDecoder::DecodeResult decodeWebP(
    const std::vector<char>& inputBuffer, bool needsDecoding,
    bool straightRGBA = false)
{
    ImageDecoder::DecodeResult result;

    READ_DATA readData;
    readData.mem = (unsigned char*)inputBuffer.data();
    readData.size = inputBuffer.size();
    readData.pos = 0;

    int width = 0, height = 0;

    if (needsDecoding) {
#ifdef PORT_PIXEL_ORDER_RGBA
        result.m_buffer =
            WebPDecodeRGBA(readData.mem, readData.size, &width, &height);
#else
        result.m_buffer =
            straightRGBA
                ? WebPDecodeRGBA(readData.mem, readData.size, &width, &height)
                : WebPDecodeBGRA(readData.mem, readData.size, &width, &height);
#endif
        if (result.m_buffer == nullptr) {
            return result;
        }
        // libwebp returns straight alpha; fully transparent pixels can keep
        // color data that would otherwise show through.
        if (!straightRGBA) {
            convertImageBufferAsPremultipliedAlphaIfNeeds(
                result.m_buffer, width, width * 4, height);
        }
    } else {
        if (!WebPGetInfo(readData.mem, readData.size, &width, &height)) {
            return result;
        }
    }
    result.m_width = width;
    result.m_height = height;
    result.m_stride = result.m_width * 4;
    result.m_isSuccessful = true;

    return result;
}
#endif

static ImageDecoder::DecodeResult scaleDownIfNeeds(
    const ImageDecoder::DecodeResult& original, uint8_t* targetBuffer,
    bool full, uint32_t needsDownScaleImageResourceLargerThan,
    float devicePixelRatio)
{
    ImageDecoder::DecodeResult scaleDownedResult = original;
    uint64_t wh = original.m_width * original.m_height;
    float newScale = 1;
    if (needsDownScaleImageResourceLargerThan &&
        wh >= needsDownScaleImageResourceLargerThan) {
        if (wh > 7680 * 4320) {
            newScale = 1 / 8.f;
        } else if (wh > 3840 * 2160) {
            newScale = 1 / 4.f;
        } else if (wh > 1920 * 1080) {
            newScale = 1 / 2.f;
        }
    } else if (devicePixelRatio < 1 && original.m_width > 128 &&
               original.m_height > 128) {
        newScale = devicePixelRatio;
    }

    if (newScale != 1) {
        STARFISH_ASSERT(newScale < 1);
        scaleDownedResult.m_width = original.m_width * newScale;
        scaleDownedResult.m_height = original.m_height * newScale;
        scaleDownedResult.m_stride = scaleDownedResult.m_width * 4;

        if (full) {
            if (!targetBuffer) {
                scaleDownedResult.m_buffer = (uint8_t*)malloc(
                    scaleDownedResult.m_stride * scaleDownedResult.m_height);
            } else {
                scaleDownedResult.m_buffer = targetBuffer;
            }

            Canvas::resizeImage(
                original.m_buffer, original.m_width, original.m_height,
                original.m_stride, scaleDownedResult.m_buffer,
                scaleDownedResult.m_width, scaleDownedResult.m_height,
                scaleDownedResult.m_stride);
        }

        STARFISH_LOG_INFO("Downscale image(%zu,%zu -> %zu,%zu)",
                          original.m_width, original.m_height,
                          scaleDownedResult.m_width,
                          scaleDownedResult.m_height);
    }

    return scaleDownedResult;
}

static ImageDecoder::DecodeResult decodeBuffer(
    const std::vector<char>& inputBuffer, bool full,
    uint32_t needsDownScaleImageResourceLargerThan, float devicePixelRatio)
{
    ImageDecoder::DecodeResult originalResult;
    if (isPNGFormat(inputBuffer)) {
        originalResult = decodePNG(inputBuffer, full);
    } else if (isJPGFormat(inputBuffer)) {
        originalResult =
            decodeJPG(inputBuffer, full, needsDownScaleImageResourceLargerThan);
    } else if (isGIFFormat(inputBuffer)) {
        originalResult = decodeGIF(inputBuffer, full);
        // Do not down scale.
        return originalResult;
#if defined(STARFISH_ENABLE_WEBP)
    } else if (isWebPFormat(inputBuffer)) {
        originalResult = decodeWebP(inputBuffer, full);
#endif
    } else {
        return ImageDecoder::DecodeResult();
    }

    ImageDecoder::DecodeResult scaleDownedResult = scaleDownIfNeeds(
        originalResult, nullptr, full, needsDownScaleImageResourceLargerThan,
        devicePixelRatio);
    if (scaleDownedResult.m_buffer != originalResult.m_buffer) {
        free(originalResult.m_buffer);
    }

    return scaleDownedResult;
}

ImageDecoder::DecodeResult ImageDecoder::decodeJustImageSize()
{
    return decodeBuffer(m_inputBuffer, false,
                        m_needsDownScaleImageResourceLargerThan,
                        m_devicePixelRatio);
}

ImageDecoder::DecodeResult ImageDecoder::decode()
{
    return decodeBuffer(m_inputBuffer, true,
                        m_needsDownScaleImageResourceLargerThan,
                        m_devicePixelRatio);
}

ImageDecoder::DecodeResult ImageDecoder::decodeStraightRGBA(size_t width,
                                                            size_t height,
                                                            bool needsDecoding)
{
    // JPEG has no alpha and GIF alpha is 0 or 255, so decode() already
    // holds their colors.
    DecodeResult (*decodeFile)(const std::vector<char>&, bool, bool) = nullptr;
    if (isPNGFormat(m_inputBuffer)) {
        decodeFile = decodePNG;
#if defined(STARFISH_ENABLE_WEBP)
    } else if (isWebPFormat(m_inputBuffer)) {
        decodeFile = decodeWebP;
#endif
    }
    if (!decodeFile) {
        return DecodeResult();
    }
    // decode() downscales premultiplied colors, so an image kept at another
    // size has no straight form of that size; the header tells before any
    // pixel is decoded.
    DecodeResult header = decodeFile(m_inputBuffer, false, true);
    if (!header.m_isSuccessful || header.m_width != width ||
        header.m_height != height || header.m_stride != width * 4) {
        return DecodeResult();
    }
    if (!needsDecoding) {
        return header;
    }
    return decodeFile(m_inputBuffer, true, true);
}

bool ImageDecoder::isAnimatedGIF(const std::vector<char>& inputBuffer)
{
    ImageDecoder::DecodeResult result = decodeGIF(inputBuffer, true);
    if (result.m_buffer) {
        free(result.m_buffer);
    }

    return result.m_isAnimatedGIF;
}

bool ImageDecoder::prepareAnimatedGIF()
{
    GifFileType* gifFile = (GifFileType*)m_gifFile;
    GifRowType* gifBuffer = (GifRowType*)m_gifBuffer;

    if (m_loopCount == 0) {
        return false;
    }

    if (gifFile == nullptr) {
        int errorCode = 0;
        int size = 0;

        m_gifReadData.mem = (void*)m_inputBuffer.data();
        m_gifReadData.pos = 0;
        m_gifReadData.size = m_inputBuffer.size();
#ifdef GIF_LIB_VERSION
        gifFile = DGifOpen(&m_gifReadData, gifRead);
#else
        gifFile = DGifOpen(&m_gifReadData, gifRead, &errorCode);
#endif
        if (!gifFile) {
            STARFISH_LOG_ERROR("Could not open GIF file");
            return false;
        }
        if (!isGIFScreenSizeAcceptable(gifFile->SWidth, gifFile->SHeight) ||
            !(gifBuffer = allocateTarget(gifFile->SWidth, gifFile->SHeight))) {
            releaseGIFResource(gifFile, nullptr, 0);
            return false;
        }
        m_gifFile = gifFile;
        m_gifBuffer = gifBuffer;
    }
    return true;
}

ImageDecoder::DecodeResult ImageDecoder::nextFrameOfAnimatedGIF(
    uint8_t* targetBuffer, size_t targetWidth, size_t targetHeight)
{
    bool isNewFrame = false;
    int extCode = 0;
    int errorCode = 0;
    int transparentIndex = -1;
    GifDisposeMethod disposeMethod = GifDisposeMethod::None;
    ColorMapObject* colorMap = nullptr;
    GifRecordType recordType = UNDEFINED_RECORD_TYPE;
    GIFFrameRect visible;
    DecodeResult result;

    if (!prepareAnimatedGIF()) {
        return result;
    }

    GifFileType* gifFile = (GifFileType*)m_gifFile;
    GifRowType* gifBuffer = (GifRowType*)m_gifBuffer;
    result.m_width = gifFile->SWidth;
    result.m_height = gifFile->SHeight;
    result.m_stride = result.m_width * 4;
    result.m_buffer = targetBuffer;
    STARFISH_ASSERT((result.m_width * result.m_height) ==
                    (targetWidth * targetHeight));

    // A read error (e.g. truncated data) ends the animation; giflib leaves
    // its outputs untouched then, so retrying would never make progress.
    auto stopOnError = [&]() {
        releaseGIFResource(gifFile, gifBuffer, result.m_height);
        m_gifFile = nullptr;
        m_gifBuffer = nullptr;
        m_gifPassStarted = false;
        return DecodeResult();
    };

    do {
        if (DGifGetRecordType(gifFile, &recordType) == GIF_ERROR) {
            return stopOnError();
        }
        switch (recordType) {
        case IMAGE_DESC_RECORD_TYPE:
            errorCode = DGifGetImageDesc(gifFile);
            if (errorCode == GIF_ERROR) {
                return stopOnError();
            }

            colorMap = (gifFile->Image.ColorMap ? gifFile->Image.ColorMap
                                                : gifFile->SColorMap);

            readGIFFrame(gifFile, gifBuffer, result.m_width, result.m_height);

            STARFISH_RELEASE_ASSERT(result.m_buffer != nullptr);
            if (!m_gifPassStarted) {
                // Each pass starts from a fully transparent canvas.
                memset(result.m_buffer, 0, result.m_stride * result.m_height);
                m_gifPassStarted = true;
            } else if (m_gifPrevDispose != GifDisposeMethod::None) {
                // Dispose the previous frame's area before drawing this one.
                // "Restore to background" clears it to transparent (like
                // browsers, the logical screen background color is ignored);
                // "restore to previous" puts back what was under it.
                size_t lineBytes = m_gifPrevWidth * 4;
                for (size_t h = 0; h < m_gifPrevHeight; h++) {
                    uint8_t* line = result.m_buffer +
                                    (m_gifPrevTop + h) * result.m_stride +
                                    m_gifPrevLeft * 4;
                    if (m_gifPrevDispose == GifDisposeMethod::Background) {
                        memset(line, 0, lineBytes);
                    } else {
                        memcpy(line, m_gifPrevSnapshot.data() + h * lineBytes,
                               lineBytes);
                    }
                }
            }

            visible = visibleGIFFrameRect(gifFile->Image, result.m_width,
                                          result.m_height);
            m_gifPrevDispose = disposeMethod;
            m_gifPrevLeft = visible.left;
            m_gifPrevTop = visible.top;
            m_gifPrevWidth = visible.width;
            m_gifPrevHeight = visible.height;
            if (disposeMethod == GifDisposeMethod::RestorePrevious) {
                // Save what is under this frame so it can be restored.
                size_t lineBytes = m_gifPrevWidth * 4;
                m_gifPrevSnapshot.resize(lineBytes * m_gifPrevHeight);
                for (size_t h = 0; h < m_gifPrevHeight; h++) {
                    memcpy(m_gifPrevSnapshot.data() + h * lineBytes,
                           result.m_buffer +
                               (m_gifPrevTop + h) * result.m_stride +
                               m_gifPrevLeft * 4,
                           lineBytes);
                }
            }
            {
                // Convert GIF to RGBA
                GifRowType gifRow = nullptr;
                GifColorType* colorMapEntry = nullptr;
                GifByteType* buffer = nullptr;
                // A frame with neither a local nor a global color table has
                // no colors to paint.
                const int colorCount = colorMap ? colorMap->ColorCount : 0;

                for (size_t h = visible.top; h < visible.top + visible.height;
                     h++) {
                    gifRow = gifBuffer[h];
                    for (size_t w = visible.left;
                         w < visible.left + visible.width; w++) {
                        buffer = result.m_buffer + h * result.m_stride + w * 4;

                        // http://giflib.sourceforge.net/whatsinagif/animation_and_transparency.html
                        // An index past a short color table has no color
                        // either; leave it transparent like decodeGIF().
                        if (gifRow[w] != transparentIndex &&
                            gifRow[w] < colorCount) {
                            colorMapEntry = &colorMap->Colors[gifRow[w]];
                            setTargetPixel(buffer, colorMapEntry);
                        }
                        buffer = buffer + 4;
                    }
                }
            }
            isNewFrame = true;

            break;
        case EXTENSION_RECORD_TYPE: {
            GifByteType* extension = nullptr;
            if (DGifGetExtension(gifFile, &extCode, &extension) == GIF_ERROR)
                return stopOnError();
            // Null at once for an extension without data.
            while (extension != nullptr) {
                switch (extCode) {
                case COMMENT_EXT_FUNC_CODE: {
                    break;
                }
                case GRAPHICS_EXT_FUNC_CODE: {
                    const int flags = extension[1];
                    const int dispose =
                        (flags >> GIF_DISPOSE_SHIFT) & GIF_DISPOSE_MASK;
                    const int delay = extension[2] | (extension[3] << 8);
                    result.delay = delay;
                    if (extension[0] != 4) {
                        return result;
                    }
                    if (dispose == 2) {
                        disposeMethod = GifDisposeMethod::Background;
                    } else if (dispose == 3) {
                        disposeMethod = GifDisposeMethod::RestorePrevious;
                    } else {
                        disposeMethod = GifDisposeMethod::None;
                    }
                    transparentIndex =
                        (flags & GIF_TRANSPARENT_MASK) ? extension[4] : -1;
                    break;
                }
                case PLAINTEXT_EXT_FUNC_CODE: {
                    break;
                }
                case APPLICATION_EXT_FUNC_CODE: {
                    // http://giflib.sourceforge.net/whatsinagif/bits_and_bytes.html#application_extension_block
                    // Recognize and parse NAB extension
                    if (!m_hasLoopCount &&
                        extension[0] == 11) { // Length of "NETSCAPE2.0" string
                        if (!memcmp(extension + 1, "NETSCAPE2.0", 11)) {
                            if (DGifGetExtensionNext(gifFile, &extension) ==
                                    GIF_ERROR ||
                                extension == NULL) {
                                return result;
                            }
                            if (extension[0] != 3 && extension[1] != 1) {
                                // wrong size/marker
                                break;
                            }

                            int loop_count =
                                extension[2] |
                                (extension[3] << 8); // Extract loop count value
                            if (loop_count == 0) {
                                m_loopCount = -1;
                            } else {
                                m_loopCount = loop_count;
                            }
                            m_hasLoopCount = true;
                        }
                    }
                    break;
                }
                default:
                    break;
                }
                if (DGifGetExtensionNext(gifFile, &extension) == GIF_ERROR) {
                    return stopOnError();
                }
            }
            break;
        }
        case TERMINATE_RECORD_TYPE: {
#ifdef GIF_LIB_VERSION
            DGifCloseFile(gifFile);
#elif GIFLIB_MAJOR >= 5 && GIFLIB_MINOR >= 1
            DGifCloseFile(gifFile, &errorCode);
#else
            DGifCloseFile(gifFile);
#endif
            if (m_loopCount > 0) {
                m_loopCount--;
            }

            m_gifReadData.mem = (void*)m_inputBuffer.data();
            m_gifReadData.pos = 0;
            m_gifReadData.size = m_inputBuffer.size();
#ifdef GIF_LIB_VERSION
            gifFile = DGifOpen(&m_gifReadData, gifRead);
#else
            gifFile = DGifOpen(&m_gifReadData, gifRead, &errorCode);
#endif
            result.m_isSuccessful = false;
            result.delay = 0;
            m_gifFile = gifFile;
            m_gifPassStarted = false;
        } break;
        default:
            STARFISH_LOG_WARN("Unhandled record type!");
            break;
        }
        if (isNewFrame) {
            break;
        }
    } while (recordType != TERMINATE_RECORD_TYPE);

    if (colorMap == nullptr) {
        releaseGIFResource(gifFile, gifBuffer, result.m_height);
        // These handles are copied from members. After releasing these,
        // original members must be initialized to null.
        m_gifFile = nullptr;
        m_gifBuffer = nullptr;
        m_gifPassStarted = false;
        return result;
    }
    result.m_isSuccessful = true;
    return result;
}

ImageDecoder::~ImageDecoder()
{
    if (m_gifFile) {
        GifFileType* gifFile = (GifFileType*)m_gifFile;
        GifRowType* gifBuffer = (GifRowType*)m_gifBuffer;
        releaseGIFResource(gifFile, gifBuffer, gifFile->SHeight);
        m_gifFile = nullptr;
        m_gifBuffer = nullptr;
    }
}

} // namespace Starfish

#endif

#if defined(PORT_IMAGEDECODER_BACKEND_MOCK)

namespace Starfish {

ImageDecoder::~ImageDecoder()
{
}

ImageDecoder::DecodeResult ImageDecoder::decodeJustImageSize()
{
    return ImageDecoder::DecodeResult();
}

ImageDecoder::DecodeResult ImageDecoder::decode()
{
    return ImageDecoder::DecodeResult();
}

ImageDecoder::DecodeResult ImageDecoder::decodeStraightRGBA(size_t width,
                                                            size_t height,
                                                            bool needsDecoding)
{
    return ImageDecoder::DecodeResult();
}

bool ImageDecoder::prepareAnimatedGIF()
{
    return false;
}

bool ImageDecoder::isAnimatedGIF(const std::vector<char>& inputBuffer)
{
    return false;
}

ImageDecoder::DecodeResult ImageDecoder::nextFrameOfAnimatedGIF(
    uint8_t* targetBuffer, size_t targetWidth, size_t targetHeight)
{
    return ImageDecoder::DecodeResult();
}
} // namespace Starfish
#endif
