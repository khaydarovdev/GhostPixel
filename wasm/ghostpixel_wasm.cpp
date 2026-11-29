// GhostPixel - Team TriLogy
// ghostpixel_wasm.cpp : the bridge between the C++ core and the website.
//
// The website does no steganography or detection itself. Every hide,
// reveal, scan and BMP read/write is done by the C++ functions in src/,
// compiled to WebAssembly. This file only exposes them with plain C
// signatures (numbers and pointers) that JavaScript can call.
//
// Memory protocol:
//   - JavaScript asks for memory with gp_alloc, copies bytes in, calls a
//     function, then frees with gp_free.
//   - Images travel as (width, height, pointer to width*height*3 B,G,R bytes).
//     Functions that change an image write the result back into that buffer.
//   - Variable-size results (messages, JSON reports, BMP files) go into one
//     shared output buffer read with gp_out_ptr / gp_out_len.
//   - Error text from the C++ code is read with gp_err_ptr / gp_err_len.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../src/bmp.h"
#include "../src/cipher.h"
#include "../src/detect.h"
#include "../src/stego.h"

#define GP_EXPORT(name) extern "C" __attribute__((export_name(#name)))

namespace {

std::vector<unsigned char> gOut;   // shared output buffer
std::string gError;                // last error message
std::string gCandidate;            // what a wrong password decrypts to
std::uint32_t gRevealLength = 0;   // message length from the header
int gImageWidth = 0;               // size of the last decoded BMP
int gImageHeight = 0;

void setOut(const std::string& s) { gOut.assign(s.begin(), s.end()); }

Image makeImage(int w, int h, const unsigned char* px) {
    Image image;
    image.width = w;
    image.height = h;
    image.pixels.assign(px, px + static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 3);
    return image;
}

void copyBack(const Image& image, unsigned char* px) {
    std::memcpy(px, image.pixels.data(), image.pixels.size());
}

std::string bytesToString(const unsigned char* p, std::uint32_t n) {
    return std::string(reinterpret_cast<const char*>(p), n);
}

// ---- tiny JSON writer for the detection report ----
void jsonNumber(std::string& j, double v) {
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%.17g", v);
    j += buf;
}

void jsonArray(std::string& j, const std::vector<double>& values) {
    j += '[';
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i) j += ',';
        jsonNumber(j, values[i]);
    }
    j += ']';
}

std::string reportToJson(const DetectReport& r) {
    std::string j;
    j.reserve(4096);
    j += "{\"score\":" + std::to_string(r.score);
    j += ",\"statisticalScore\":" + std::to_string(r.statisticalScore);
    j += ",\"verdict\":\"" + r.verdict + "\"";
    j += ",\"signatureFound\":";
    j += r.signatureFound ? "true" : "false";
    j += ",\"signatureLength\":" + std::to_string(r.signatureLength);
    j += ",\"rsWholeImage\":"; jsonNumber(j, r.rsWholeImage);
    j += ",\"rsStartRegion\":"; jsonNumber(j, r.rsStartRegion);
    j += ",\"chiStartP\":"; jsonNumber(j, r.chiStartP);
    j += ",\"estimatedPayloadPercent\":"; jsonNumber(j, r.estimatedPayloadPercent);
    j += ",\"imageWidth\":" + std::to_string(r.imageWidth);
    j += ",\"bands\":[";
    for (std::size_t i = 0; i < r.bands.size(); ++i) {
        const BandResult& b = r.bands[i];
        if (i) j += ',';
        j += "{\"fraction\":"; jsonNumber(j, b.fraction);
        j += ",\"rows\":" + std::to_string(b.rows);
        j += ",\"skipped\":";
        j += b.skipped ? "true" : "false";
        j += ",\"rs\":"; jsonNumber(j, b.rs);
        j += ",\"chi\":"; jsonNumber(j, b.chiP);
        j += ",\"suspicion\":"; jsonNumber(j, b.suspicion);
        j += '}';
    }
    j += "],\"heat\":{\"blockSize\":" + std::to_string(r.heat.blockSize);
    j += ",\"cols\":" + std::to_string(r.heat.cols);
    j += ",\"rows\":" + std::to_string(r.heat.rows);
    j += ",\"raw\":"; jsonArray(j, r.heat.raw);
    j += ",\"cells\":"; jsonArray(j, r.heat.cells);
    j += "}}";
    return j;
}

}  // namespace

// ---------------------------------------------------------------- memory
GP_EXPORT(gp_alloc) unsigned char* gp_alloc(std::uint32_t size) {
    return static_cast<unsigned char*>(std::malloc(size ? size : 1));
}
GP_EXPORT(gp_free) void gp_free(unsigned char* p) { std::free(p); }
GP_EXPORT(gp_out_ptr) const unsigned char* gp_out_ptr() { return gOut.data(); }
GP_EXPORT(gp_out_len) std::uint32_t gp_out_len() { return static_cast<std::uint32_t>(gOut.size()); }
GP_EXPORT(gp_err_ptr) const char* gp_err_ptr() { return gError.c_str(); }
GP_EXPORT(gp_err_len) std::uint32_t gp_err_len() { return static_cast<std::uint32_t>(gError.size()); }

// ------------------------------------------------------------- constants
GP_EXPORT(gp_header_bytes) std::uint32_t gp_header_bytes() {
    return static_cast<std::uint32_t>(kPayloadHeaderBytes);
}
GP_EXPORT(gp_heat_threshold) double gp_heat_threshold() { return kHeatThreshold; }

// ---------------------------------------------------------------- cipher
GP_EXPORT(gp_fnv1a) std::uint32_t gp_fnv1a(const unsigned char* data, std::uint32_t len) {
    return fnv1a(bytesToString(data, len));
}
GP_EXPORT(gp_xor) void gp_xor(const unsigned char* data, std::uint32_t len,
                              const unsigned char* pw, std::uint32_t pwLen) {
    setOut(xorCipher(bytesToString(data, len), bytesToString(pw, pwLen)));
}

// ----------------------------------------------------------------- stego
GP_EXPORT(gp_capacity) std::uint32_t gp_capacity(int w, int h) {
    Image image;
    image.width = w;
    image.height = h;
    image.pixels.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 3);
    return static_cast<std::uint32_t>(capacityBytes(image));
}

// Returns 1 on success (pixels rewritten in place), 0 on error (see gp_err_*).
GP_EXPORT(gp_hide) int gp_hide(int w, int h, unsigned char* px,
                               const unsigned char* msg, std::uint32_t msgLen,
                               const unsigned char* pw, std::uint32_t pwLen) {
    Image image = makeImage(w, h, px);
    gError.clear();
    if (!hideMessage(image, bytesToString(msg, msgLen), bytesToString(pw, pwLen), gError)) {
        return 0;
    }
    copyBack(image, px);
    return 1;
}

GP_EXPORT(gp_find_signature) std::uint32_t gp_find_signature(int w, int h, const unsigned char* px) {
    Image image = makeImage(w, h, px);
    std::uint32_t length = 0;
    return findSignature(image, length) ? length : 0;
}

// 0 ok, 1 no message, 2 damaged, 3 wrong password or damaged.
// The message (when ok) is in the output buffer, the decrypted candidate in gp_cand_*.
GP_EXPORT(gp_reveal) int gp_reveal(int w, int h, const unsigned char* px,
                                   const unsigned char* pw, std::uint32_t pwLen) {
    Image image = makeImage(w, h, px);
    std::string message;
    RevealStatus s = revealMessageDetailed(image, bytesToString(pw, pwLen), message, gCandidate, gRevealLength);
    setOut(message);
    switch (s) {
        case RevealStatus::Ok: return 0;
        case RevealStatus::NoMessage: return 1;
        case RevealStatus::Damaged: return 2;
        case RevealStatus::WrongPasswordOrDamaged: return 3;
    }
    return 3;
}
GP_EXPORT(gp_reveal_length) std::uint32_t gp_reveal_length() { return gRevealLength; }
GP_EXPORT(gp_cand_ptr) const char* gp_cand_ptr() { return gCandidate.data(); }
GP_EXPORT(gp_cand_len) std::uint32_t gp_cand_len() { return static_cast<std::uint32_t>(gCandidate.size()); }

GP_EXPORT(gp_write_lsb) void gp_write_lsb(int w, int h, unsigned char* px, std::uint32_t firstBit,
                                          const unsigned char* bytes, std::uint32_t n) {
    Image image = makeImage(w, h, px);
    writeBytesToLsb(image, firstBit, bytesToString(bytes, n));
    copyBack(image, px);
}

GP_EXPORT(gp_read_lsb) void gp_read_lsb(int w, int h, const unsigned char* px,
                                        std::uint32_t firstBit, std::uint32_t count) {
    Image image = makeImage(w, h, px);
    setOut(readBytesFromLsb(image, firstBit, count));
}

GP_EXPORT(gp_embed_random) void gp_embed_random(int w, int h, unsigned char* px,
                                                double fraction, std::uint32_t seed) {
    Image image = makeImage(w, h, px);
    embedRandomBits(image, fraction, seed);
    copyBack(image, px);
}

// ---------------------------------------------------------------- detect
// The full DetectReport as JSON in the output buffer.
GP_EXPORT(gp_analyze) void gp_analyze(int w, int h, const unsigned char* px) {
    setOut(reportToJson(analyzeImage(makeImage(w, h, px))));
}

GP_EXPORT(gp_render_heatmap) void gp_render_heatmap(int w, int h, unsigned char* px) {
    Image image = makeImage(w, h, px);
    copyBack(renderHeatMap(image, analyzeImage(image)), px);
}

GP_EXPORT(gp_payload_pixels) std::uint32_t gp_payload_pixels(int w, int h, std::uint32_t length) {
    Image image;
    image.width = w;
    image.height = h;
    return static_cast<std::uint32_t>(payloadPixels(image, length));
}

// ------------------------------------------------------------------- bmp
// Returns 1 and puts the B,G,R pixels in the output buffer, or 0 with an error.
GP_EXPORT(gp_decode_bmp) int gp_decode_bmp(const unsigned char* data, std::uint32_t len) {
    Image image;
    gError.clear();
    if (!decodeBmp(data, len, image, gError)) return 0;
    gImageWidth = image.width;
    gImageHeight = image.height;
    gOut = std::move(image.pixels);
    return 1;
}
GP_EXPORT(gp_image_width) int gp_image_width() { return gImageWidth; }
GP_EXPORT(gp_image_height) int gp_image_height() { return gImageHeight; }

GP_EXPORT(gp_encode_bmp) int gp_encode_bmp(int w, int h, const unsigned char* px) {
    gError.clear();
    return encodeBmp(makeImage(w, h, px), gOut, gError) ? 1 : 0;
}
