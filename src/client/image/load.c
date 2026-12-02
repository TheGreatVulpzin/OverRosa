/* Image loading by file or memory buffer. PNG is the only format.
 * The JPEG, BMP, PSD, HDR and TGA readers are not part of this client: every image comes from a
 * file that a server or a mod may have made, and each reader is more code that such a file can
 * attack. A format test reads from the start and puts the file back where it was.
 */
#include "image/load.h"
#include "assets.h"
#include "client.h"
#include "image/io.h"
#include "image/png.h"
#include "sr_os.h"
#include "sr_runtime.h"

enum {
    LOAD_SCAN_TYPE = 1,
    LOAD_SCAN_HEADER = 2,
    LOAD_ERROR_OPEN = 0x111004,
    LOAD_ERROR_TYPE_FILE = 0x111010,
    LOAD_ERROR_TYPE_MEMORY = 0x111024
};

/* The text of the last failure. */
char *stbi_failure_reason(void)
{
    return cl_data_image_error;
}

/* Free the pixels of an image. */
void stbi_image_free(void *pixels)
{
    os_free(pixels);
}

/* Open a file by its name for binary reading. */
static void *open_image_file(const char *filename)
{
    return asset_open(filename);
}

/* Test a PNG file. The file goes back to its position before the test. */
int stbi_png_test_file(void *file)
{
    PngImage image;
    long position = image_tell(file);
    int result;

    start_file(&image.reader, file);
    result = parse_png_file(&image, LOAD_SCAN_TYPE, 0);
    image_seek_set(file, position);
    return result;
}

/* Test a PNG buffer. */
int stbi_png_test_memory(const uint8_t *buffer, int length)
{
    PngImage image;

    start_mem(&image.reader, buffer, length);
    return parse_png_file(&image, LOAD_SCAN_TYPE, 0);
}

/* Load a PNG file by its name. */
uint8_t *stbi_png_load(const char *filename, int *x, int *y, int *comp, int requested)
{
    uint8_t *data;
    void *file = open_image_file(filename);

    if (!file)
        return NULL;
    data = stbi_png_load_from_file(file, x, y, comp, requested);
    os_fclose(file);
    return data;
}

/* Load a PNG from an open file. */
uint8_t *stbi_png_load_from_file(void *file, int *x, int *y, int *comp, int requested)
{
    PngImage image;

    start_file(&image.reader, file);
    return do_png(&image, (unsigned *)x, (unsigned *)y, comp, requested);
}

/* Load a PNG from a buffer. */
uint8_t *stbi_png_load_from_memory(const uint8_t *buffer, int length, int *x, int *y, int *comp, int requested)
{
    PngImage image;

    start_mem(&image.reader, buffer, length);
    return do_png(&image, (unsigned *)x, (unsigned *)y, comp, requested);
}

/* Read the size and the channels of a PNG file by its name. Return 0 when the file is not a PNG. */
int stbi_png_info(const char *filename, int *x, int *y, int *comp)
{
    PngImage image;
    void *file = open_image_file(filename);

    if (!file)
        return 0;
    start_file(&image.reader, file);
    if (parse_png_file(&image, LOAD_SCAN_HEADER, 0)) {
        if (x)
            *x = (int)image.reader.width;
        if (y)
            *y = (int)image.reader.height;
        if (comp)
            *comp = image.reader.channels;
        os_fclose(file);
        return 1;
    }
    os_fclose(file);
    return 0;
}

/* Load an image file by its name. */
uint8_t *stbi_load(const char *filename, int *x, int *y, int *comp, int requested)
{
    uint8_t *result;
    void *file = open_image_file(filename);

    if (!file) {
        image_fail(LOAD_ERROR_OPEN);
        return NULL;
    }
    result = stbi_load_from_file(file, x, y, comp, requested);
    os_fclose(file);
    return result;
}

/* Load an image from an open file. A file that is not a PNG fails. */
uint8_t *stbi_load_from_file(void *file, int *x, int *y, int *comp, int requested)
{
    if (stbi_png_test_file(file))
        return stbi_png_load_from_file(file, x, y, comp, requested);
    image_fail(LOAD_ERROR_TYPE_FILE);
    return NULL;
}

/* Load an image from a buffer. A buffer that is not a PNG fails. */
uint8_t *stbi_load_from_memory(const uint8_t *buffer, int length, int *x, int *y, int *comp, int requested)
{
    if (stbi_png_test_memory(buffer, length))
        return stbi_png_load_from_memory(buffer, length, x, y, comp, requested);
    image_fail(LOAD_ERROR_TYPE_MEMORY);
    return NULL;
}
