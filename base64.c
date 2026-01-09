/*
 * base64.c
 * 
 * Base64 decoding for Carbon XIB files.
 * 
 * Carbon XIB files often contain base64-encoded UTF-8 strings for titles
 * and labels. Unfortunately, these strings are sometimes truncated (missing
 * the final padding characters), which requires special handling.
 * 
 * Copyright (c) 2025 Pascal Harris, 45RPM Software
 * Licensed under the MIT License
 */

#include "carbon2cocoa.h"
#include <string.h>

/*
 * Base64 decoding table.
 * Maps ASCII characters to their 6-bit values, or -1 for invalid chars.
 */
static const int8_t base64_decode_table[256] = {
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, /* 0-15 */
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, /* 16-31 */
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 62, -1, -1, -1, 63, /* 32-47: +, / */
    52, 53, 54, 55, 56, 57, 58, 59, 60, 61, -1, -1, -1, -1, -1, -1, /* 48-63: 0-9 */
    -1,  0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, /* 64-79: A-O */
    15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, -1, -1, -1, -1, -1, /* 80-95: P-Z */
    -1, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, /* 96-111: a-o */
    41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, -1, -1, -1, -1, -1, /* 112-127: p-z */
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1
};

/**
 * Attempt to decode base64 with a specific suffix added.
 * 
 * @param input Original base64 string
 * @param suffix Suffix to append (e.g., "w==", "=", "")
 * @param output Buffer for decoded output
 * @param output_size Size of output buffer
 * @return true if decoding succeeded, false otherwise
 */
static bool try_decode_with_suffix(const char *input, const char *suffix,
                                   char *output, size_t output_size) {
    /* Build the padded input string */
    size_t input_len = strlen(input);
    size_t suffix_len = strlen(suffix);
    size_t total_len = input_len + suffix_len;
    
    /* Calculate additional padding needed to make length multiple of 4 */
    size_t padding_needed = (4 - (total_len % 4)) % 4;
    size_t padded_len = total_len + padding_needed;
    
    /* Create working buffer */
    char *padded = malloc(padded_len + 1);
    if (padded == NULL) {
        return false;
    }
    
    /* Copy input + suffix + padding */
    memcpy(padded, input, input_len);
    memcpy(padded + input_len, suffix, suffix_len);
    for (size_t i = 0; i < padding_needed; i++) {
        padded[total_len + i] = '=';
    }
    padded[padded_len] = '\0';
    
    /* Count actual data characters (non-padding) */
    size_t data_chars = 0;
    for (size_t i = 0; i < padded_len; i++) {
        if (padded[i] != '=') {
            data_chars++;
        }
    }
    
    /* Validate: data characters cannot be 1 more than multiple of 4 */
    if (data_chars % 4 == 1) {
        free(padded);
        return false;
    }
    
    /* Decode */
    size_t out_pos = 0;
    uint32_t buffer = 0;
    int bits_collected = 0;
    
    for (size_t i = 0; i < padded_len && out_pos < output_size - 1; i++) {
        char c = padded[i];
        
        if (c == '=') {
            /* Padding - stop processing */
            break;
        }
        
        int8_t value = base64_decode_table[(unsigned char)c];
        if (value < 0) {
            /* Invalid character */
            free(padded);
            return false;
        }
        
        buffer = (buffer << 6) | (uint32_t)value;
        bits_collected += 6;
        
        if (bits_collected >= 8) {
            bits_collected -= 8;
            output[out_pos++] = (char)((buffer >> bits_collected) & 0xFF);
        }
    }
    
    output[out_pos] = '\0';
    free(padded);
    
    /* Verify the result is valid UTF-8 (basic check) */
    for (size_t i = 0; i < out_pos; i++) {
        unsigned char c = (unsigned char)output[i];
        /* Check for invalid UTF-8 lead bytes */
        if (c >= 0x80 && c < 0xC0 && i == 0) {
            return false;  /* Continuation byte at start */
        }
        if (c >= 0xFE) {
            return false;  /* Invalid UTF-8 bytes */
        }
    }
    
    return true;
}

/**
 * Decode a base64-encoded string, handling truncated Carbon XIB strings.
 * 
 * Carbon XIB files sometimes contain truncated base64 strings that are
 * missing the final padding. This function tries various suffix combinations
 * to successfully decode such strings.
 * 
 * @param input Base64-encoded input string
 * @param output Buffer to receive decoded output
 * @param output_size Size of output buffer
 * @return true on success, false on failure
 */
bool base64_decode(const char *input, char *output, size_t output_size) {
    if (input == NULL || output == NULL || output_size == 0) {
        return false;
    }
    
    /* Empty input produces empty output */
    if (input[0] == '\0') {
        output[0] = '\0';
        return true;
    }
    
    /*
     * Try different suffix combinations to handle truncated base64.
     * Order matters: we try simpler/more common patterns first.
     * 
     * Common truncation patterns in Carbon XIBs:
     * - Missing "=", "==", or "===" padding
     * - Missing final encoded byte (e.g., "w==" for \x03 terminator)
     */
    static const char *suffixes[] = {
        "",      /* No suffix needed */
        "=",     /* Missing one padding char */
        "==",    /* Missing two padding chars */
        "===",   /* Missing three padding chars */
        "A==",   /* Missing null byte encoding */
        "g==",   /* Missing space encoding */
        "w==",   /* Missing \x03 terminator encoding */
        NULL
    };
    
    for (int i = 0; suffixes[i] != NULL; i++) {
        if (try_decode_with_suffix(input, suffixes[i], output, output_size)) {
            /* Remove trailing control characters */
            size_t len = strlen(output);
            while (len > 0 && (unsigned char)output[len - 1] < 0x20) {
                output[--len] = '\0';
            }
            return true;
        }
    }
    
    /* All decoding attempts failed - return false */
    output[0] = '\0';
    return false;
}
