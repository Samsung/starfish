/*
 * Copyright 2002-2011 Guillaume Cottenceau and contributors.
 *
 * This software may be freely redistributed under the terms
 * of the X11 license.
 *
 */
/*
 * Copyright (c) 2016-present Samsung Electronics Co., Ltd
 *
 *    Licensed under the Apache License, Version 2.0 (the "License");
 *    you may not use this file except in compliance with the License.
 *    You may obtain a copy of the License at
 *
 *        http://www.apache.org/licenses/LICENSE-2.0
 *
 *    Unless required by applicable law or agreed to in writing, software
 *    distributed under the License is distributed on an "AS IS" BASIS,
 *    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *    See the License for the specific language governing permissions and
 *    limitations under the License.
 */

#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <assert.h>

#include <algorithm>
#include <vector>

#define PNG_DEBUG 3
#include <png.h>

struct Color {
    unsigned char r, g, b, a;
    bool hasAlpha;
    inline bool operator ==(const Color& b)
    {
        int diff = 0;
        const int threshold = 4;
        int d;
        if (hasAlpha && b.hasAlpha) {
            d = abs((int)a - (int)b.a);
            diff += d;
            if (d > threshold) {
                return false;
            }
        }

        d = abs((int)r - (int)b.r);
        diff += d;
        if (d > threshold) {
            return false;
        }

        d = abs((int)g - (int)b.g);
        diff += d;
        if (d > threshold) {
            return false;
        }

        d = abs((int)this->b - (int)b.b);
        diff += d;
        if (d > threshold) {
            return false;
        }
        // return memcmp(this, &b, 4) == 0;
        return diff < (threshold*4);
    }

    inline bool operator !=(const Color& b)
    {
        return !this->operator ==(b);
    }
};

class Image {
public:
    virtual bool open(const char* fileName) = 0;
    virtual ~Image()
    {

    }
    virtual int width() = 0;
    virtual int height() = 0;
    virtual Color colorAt(int x, int y) = 0;
protected:

};

class ImagePng : public Image {
public:
    virtual bool open(const char* fileName)
    {
        unsigned char header[8];    // 8 is the maximum size that can be checked

        /* open file and test for it being a png */
        FILE *fp = fopen(fileName, "rb");
        if (!fp)
            abort("[read_png_file] File %s could not be opened for reading", fileName);
        fread(header, 1, 8, fp);
        if (png_sig_cmp(header, 0, 8))
            abort("[read_png_file] File %s is not recognized as a PNG file", fileName);

        /* initialize stuff */
        png_ptr = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);

        if (!png_ptr)
            abort("[read_png_file] png_create_read_struct failed");

        info_ptr = png_create_info_struct(png_ptr);
        if (!info_ptr)
            abort("[read_png_file] png_create_info_struct failed");

        if (setjmp(png_jmpbuf(png_ptr)))
            abort("[read_png_file] Error during init_io");

        png_init_io(png_ptr, fp);
        png_set_sig_bytes(png_ptr, 8);

        png_read_info(png_ptr, info_ptr);

        m_width = png_get_image_width(png_ptr, info_ptr);
        m_height = png_get_image_height(png_ptr, info_ptr);
        color_type = png_get_color_type(png_ptr, info_ptr);
        bit_depth = png_get_bit_depth(png_ptr, info_ptr);

        number_of_passes = png_set_interlace_handling(png_ptr);
        png_read_update_info(png_ptr, info_ptr);

        if (png_get_color_type(png_ptr, info_ptr) == PNG_COLOR_TYPE_RGB) {
            num_palette = 3;
//            printf("RGB:%ld\n", png_get_rowbytes(png_ptr, info_ptr));
//            printf("%d %d - %d\n", m_width, m_height, num_palette );
        } else if (png_get_color_type(png_ptr, info_ptr) == PNG_COLOR_TYPE_RGBA) {
            num_palette = 4;
//            printf("RGBA:%ld\n", png_get_rowbytes(png_ptr, info_ptr));
//            printf("%d %d - %d\n", m_width, m_height, num_palette );
        } else {
            abort("[process_file] color_type of input file must be PNG_COLOR_TYPE_RGBA (%d) or PNG_COLOR_TYPE_RGB (%d) (is %d)", PNG_COLOR_TYPE_RGBA, PNG_COLOR_TYPE_RGB, png_get_color_type(png_ptr, info_ptr));
        }

        /*
        if (png_get_color_type(png_ptr, info_ptr) != PNG_COLOR_TYPE_RGBA)
            abort("[process_file] color_type of input file must be PNG_COLOR_TYPE_RGBA (%d) (is %d)", PNG_COLOR_TYPE_RGBA, png_get_color_type(png_ptr, info_ptr));
        */

        /* read file */
        if (setjmp(png_jmpbuf(png_ptr)))
            abort("[read_png_file] Error during read_image");

        row_pointers = (png_bytep*) malloc(sizeof(png_bytep) * m_height);
        for (int y = 0; y < m_height; y++)
            row_pointers[y] = (png_byte*) malloc(png_get_rowbytes(png_ptr, info_ptr));

        png_read_image(png_ptr, row_pointers);

        fclose(fp);
        return true;
    }

    void abort(const char * s, ...)
    {
        va_list args;
        va_start(args, s);
        vfprintf(stderr, s, args);
        fprintf(stderr, "\n");
        va_end(args);
        // ::abort();
        puts("[imgdiff-fail]");
        exit(-1);
    }

    virtual int width()
    {
        return m_width;
    }

    virtual int height()
    {
        return m_height;
    }
    virtual Color colorAt(int x, int y)
    {
        png_byte* row = row_pointers[y];
        png_byte* ptr = &(row[x*num_palette]);
        // printf("Pixel at position [ %d - %d ] has RGBA values: %d - %d - %d - %d\n",
        // x, y, ptr[0], ptr[1], ptr[2], ptr[3]);
        Color c;
        c.r = ptr[0];
        c.g = ptr[1];
        c.b = ptr[2];
        if (num_palette >= 4) {
            c.a = ptr[3];
            c.hasAlpha = true;
        } else {
            c.hasAlpha = false;
        }
        return c;
    }

    int m_width, m_height;
    png_byte color_type;
    png_byte bit_depth;

    png_structp png_ptr;
    png_infop info_ptr;
    int number_of_passes;
    int num_palette;
    png_bytep * row_pointers;
};



// Writes the differing pixels in red over a faded copy of the expected image.
static void writeDiff(const char* fileName, Image* result, Image* expected)
{
    int width = expected->width();
    int height = expected->height();
    std::vector<png_byte> row(width * 3);

    FILE* fp = fopen(fileName, "wb");
    if (!fp)
        return;
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png_create_info_struct(png);
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_write_struct(&png, &info);
        fclose(fp);
        return;
    }
    png_init_io(png, fp);
    png_set_IHDR(png, info, width, height, 8, PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE,
                 PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png, info);
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            Color a = result->colorAt(x, y);
            Color b = expected->colorAt(x, y);
            png_byte* p = &row[x * 3];
            if (a != b) {
                p[0] = 255;
                p[1] = 0;
                p[2] = 0;
            } else {
                p[0] = 191 + b.r / 4;
                p[1] = 191 + b.g / 4;
                p[2] = 191 + b.b / 4;
            }
        }
        png_write_row(png, row.data());
    }
    png_write_end(png, NULL);
    png_destroy_write_struct(&png, &info);
    fclose(fp);
}

int main(int argc, char *argv[])
{
    setbuf(stdout, NULL);
    setbuf(stderr, NULL);

    // --stats: exact RGB comparison as WPT reftest fuzzy metadata defines it
    // (wptrunner drops alpha), with no tolerance or noise filter.
    bool stats = argc == 4 && !strcmp(argv[1], "--stats");
    if (stats) {
        argv++;
        argc--;
    } else if (argc != 3 && argc != 4) {
        puts("usage: imgdiff <result.png> <expected.png> [<diff.png to write on failure>]");
        puts("       imgdiff --stats <a.png> <b.png>");
        return -1;
    }

    Image* i1 = new ImagePng();
    Image* i2 = new ImagePng();

    i1->open(argv[1]);
    i2->open(argv[2]);

    if ((i1->width() != i2->width()) || (i1->height() != i2->height())) {
        puts("diff: 100.0% failed[imgdiff-fail] (image size diffrent)");
        return 0;
    }

    int height = i1->height();
    int width = i1->width();
    int diffCount = 0;

    if (stats) {
        int maxDifference = 0;
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                Color a = i1->colorAt(x, y);
                Color b = i2->colorAt(x, y);
                int d = std::max(abs(a.r - b.r), std::max(abs(a.g - b.g), abs(a.b - b.b)));
                if (d) {
                    diffCount++;
                    maxDifference = std::max(maxDifference, d);
                }
            }
        }
        printf("maxDifference: %d totalPixels: %d\n", maxDifference, diffCount);
        return 0;
    }

    // 0 same
    // > 0 not same

    std::vector<std::vector<bool>> checkVector;
    checkVector.resize(height);

    for (int y = 0; y < height; y ++) {
        checkVector[y].resize(width, 0);
        for (int x = 0; x < width; x ++) {
            Color a = i1->colorAt(x, y);
            Color b = i2->colorAt(x, y);
            if (a != b) {
                diffCount++;
                checkVector[y][x] = 1;
            }
        }
    }

    if (diffCount) {
        int maxCnt = 1;
        for (int y = 0; y < height; y ++) {
            for (int x = 0; x < width; x ++) {

                if (checkVector[y][x]) {
                    int cnt = 1;
                    // n
                    if ((y > 0) && (checkVector[y-1][x])) {
                        cnt++;
                    }
                    // e
                    if ((x < (width-1)) && (checkVector[y][x+1])) {
                        cnt++;
                    }

                    // w
                    if ((x > 0) && (checkVector[y][x-1])) {
                        cnt++;
                    }

                    // s
                    if ((y < (height-1)) && (checkVector[y+1][x])) {
                        cnt++;
                    }

                    maxCnt = std::max(maxCnt, cnt);
                }

            }
        }

        if (maxCnt < 4) {
            printf("diff: %01.2f%% passed (not exactly same)(debug %d)\n", 100.f*(diffCount/((float)(width*height))), maxCnt);
        } else {
            if (argc == 4) {
                writeDiff(argv[3], i1, i2);
            }
            printf("diff: %01.2f%% failed[imgdiff-fail]\n", 100.f*(diffCount/((float)(width*height))));
        }


    } else {
        printf("diff: 0.00%% passed\n");
    }


    return 0;
}
