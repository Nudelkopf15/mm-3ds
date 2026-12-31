#pragma once

#include <functional>
#include <span>
#include "Library/Geometry/Size.h"
#include "Library/Image/Image.h"
#include "Utility/Memory/Blob.h"

namespace pcx {
/**
 * Decodes a PCX image from a `Blob`.
 *
 * @param data                          Compressed PCX image to decode.
 * @return                              Decoded `RgbaImage`.
 * @throws Exception                    On error.
 */
RgbaImage decode(const Blob &data);

/**
 * Same as `decode`, but only keeps a single line at a time.
 *
 * @param data                          Compressed PCX image.
 * @param line                          Called with the number of a line, and its pixels.
 * @return                              Whether the picture could be read.
 */
bool decodeLines(const Blob &data, const std::function<void(int y, std::span<const Color> pixels)> &line);

/**
 * @param data                          Compressed PCX image.
 * @return                              Size of the image, read from the header without decoding the pixels.
 * @throws Exception                    On error.
 */
Sizei decodeSize(const Blob &data);

Blob encode(RgbaImageView image);

/**
 * @param data                          Compressed PCX image data.
 * @return                              Whether the data signature matches the PCX format.
 */
bool detect(const Blob &data);
} // namespace pcx
