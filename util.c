/*
 * util.c
 * 
 * Utility functions for the Carbon to Cocoa XIB converter.
 * Includes string buffer operations, file I/O, and helper functions.
 * 
 * Copyright (c) 2025 Pascal Harris, 45RPM Software
 * Licensed under the MIT License
 */

#include "carbon2cocoa.h"
#include <stdarg.h>
#include <ctype.h>

/*
 * =============================================================================
 * String Buffer Implementation
 * =============================================================================
 */

/**
 * Initialize a string buffer with default capacity.
 */
bool strbuf_init(StringBuffer *buf) {
    buf->capacity = INITIAL_BUFFER_SIZE;
    buf->length = 0;
    buf->data = malloc(buf->capacity);
    
    if (buf->data == NULL) {
        return false;
    }
    
    buf->data[0] = '\0';
    return true;
}

/**
 * Free resources associated with a string buffer.
 */
void strbuf_free(StringBuffer *buf) {
    if (buf->data != NULL) {
        free(buf->data);
        buf->data = NULL;
    }
    buf->length = 0;
    buf->capacity = 0;
}

/**
 * Ensure the buffer has enough capacity for additional bytes.
 */
static bool strbuf_ensure_capacity(StringBuffer *buf, size_t additional) {
    size_t required = buf->length + additional + 1;  /* +1 for null terminator */
    
    if (required <= buf->capacity) {
        return true;
    }
    
    /* Double the capacity until we have enough */
    size_t new_capacity = buf->capacity;
    while (new_capacity < required) {
        new_capacity *= 2;
    }
    
    char *new_data = realloc(buf->data, new_capacity);
    if (new_data == NULL) {
        return false;
    }
    
    buf->data = new_data;
    buf->capacity = new_capacity;
    return true;
}

/**
 * Append a string to the buffer.
 */
bool strbuf_append(StringBuffer *buf, const char *str) {
    if (str == NULL) {
        return true;
    }
    
    size_t len = strlen(str);
    if (!strbuf_ensure_capacity(buf, len)) {
        return false;
    }
    
    memcpy(buf->data + buf->length, str, len + 1);
    buf->length += len;
    return true;
}

/**
 * Append a formatted string to the buffer.
 */
bool strbuf_appendf(StringBuffer *buf, const char *fmt, ...) {
    va_list args;
    va_list args_copy;
    
    /* First, determine the required size */
    va_start(args, fmt);
    va_copy(args_copy, args);
    
    int needed = vsnprintf(NULL, 0, fmt, args);
    va_end(args);
    
    if (needed < 0) {
        va_end(args_copy);
        return false;
    }
    
    /* Ensure we have enough capacity */
    if (!strbuf_ensure_capacity(buf, (size_t)needed)) {
        va_end(args_copy);
        return false;
    }
    
    /* Now format into the buffer */
    vsnprintf(buf->data + buf->length, needed + 1, fmt, args_copy);
    buf->length += needed;
    va_end(args_copy);
    
    return true;
}

/*
 * =============================================================================
 * XML Escape Function
 * =============================================================================
 */

/**
 * Escape special XML characters: & < > " '
 */
void xml_escape(const char *input, char *output, size_t output_size) {
    if (input == NULL || output == NULL || output_size == 0) {
        if (output != NULL && output_size > 0) {
            output[0] = '\0';
        }
        return;
    }
    
    size_t out_pos = 0;
    
    for (size_t i = 0; input[i] != '\0' && out_pos < output_size - 1; i++) {
        const char *replacement = NULL;
        size_t rep_len = 0;
        
        switch (input[i]) {
            case '&':
                replacement = "&amp;";
                rep_len = 5;
                break;
            case '<':
                replacement = "&lt;";
                rep_len = 4;
                break;
            case '>':
                replacement = "&gt;";
                rep_len = 4;
                break;
            case '"':
                replacement = "&quot;";
                rep_len = 6;
                break;
            case '\'':
                replacement = "&apos;";
                rep_len = 6;
                break;
            default:
                /* Regular character - copy if printable or whitespace */
                if (isprint((unsigned char)input[i]) || 
                    input[i] == '\n' || input[i] == '\t') {
                    output[out_pos++] = input[i];
                }
                /* Skip non-printable control characters */
                continue;
        }
        
        /* Copy replacement if it fits */
        if (replacement != NULL && out_pos + rep_len < output_size) {
            memcpy(output + out_pos, replacement, rep_len);
            out_pos += rep_len;
        }
    }
    
    output[out_pos] = '\0';
}

/*
 * =============================================================================
 * Frame/Size String Parsing
 * =============================================================================
 */

/**
 * Parse a frame string like "{{x, y}, {w, h}}" into a Rect.
 */
bool parse_frame_string(const char *frame_str, Rect *rect) {
    if (frame_str == NULL || rect == NULL) {
        return false;
    }
    
    /* Default values */
    rect->x = 0;
    rect->y = 0;
    rect->width = 100;
    rect->height = 100;
    
    /* Try to parse "{{x, y}, {w, h}}" format */
    int x, y, w, h;
    if (sscanf(frame_str, "{{%d, %d}, {%d, %d}}", &x, &y, &w, &h) == 4) {
        rect->x = x;
        rect->y = y;
        rect->width = w;
        rect->height = h;
        return true;
    }
    
    /* Try alternate format with spaces */
    if (sscanf(frame_str, "{{ %d , %d }, { %d , %d }}", &x, &y, &w, &h) == 4) {
        rect->x = x;
        rect->y = y;
        rect->width = w;
        rect->height = h;
        return true;
    }
    
    return false;
}

/**
 * Parse a size string like "{w, h}" into width/height of a Rect.
 */
bool parse_size_string(const char *size_str, Rect *rect) {
    if (size_str == NULL || rect == NULL) {
        return false;
    }
    
    /* Default values */
    rect->x = 0;
    rect->y = 0;
    rect->width = 400;
    rect->height = 300;
    
    /* Try to parse "{w, h}" format */
    int w, h;
    if (sscanf(size_str, "{%d, %d}", &w, &h) == 2) {
        rect->width = w;
        rect->height = h;
        return true;
    }
    
    return false;
}

/*
 * =============================================================================
 * File I/O Functions
 * =============================================================================
 */

/**
 * Read entire file into memory.
 * Caller is responsible for freeing the returned buffer.
 */
char *read_file(const char *filename, size_t *length) {
    FILE *fp = fopen(filename, "rb");
    if (fp == NULL) {
        fprintf(stderr, "Error: Cannot open file '%s' for reading\n", filename);
        return NULL;
    }
    
    /* Get file size */
    fseek(fp, 0, SEEK_END);
    long file_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    
    if (file_size < 0) {
        fprintf(stderr, "Error: Cannot determine size of '%s'\n", filename);
        fclose(fp);
        return NULL;
    }
    
    /* Allocate buffer */
    char *buffer = malloc((size_t)file_size + 1);
    if (buffer == NULL) {
        fprintf(stderr, "Error: Cannot allocate %ld bytes for file\n", file_size);
        fclose(fp);
        return NULL;
    }
    
    /* Read file */
    size_t bytes_read = fread(buffer, 1, (size_t)file_size, fp);
    fclose(fp);
    
    if (bytes_read != (size_t)file_size) {
        fprintf(stderr, "Error: Could not read entire file '%s'\n", filename);
        free(buffer);
        return NULL;
    }
    
    buffer[file_size] = '\0';
    
    if (length != NULL) {
        *length = (size_t)file_size;
    }
    
    return buffer;
}

/**
 * Write string to file.
 */
bool write_file(const char *filename, const char *content, size_t length) {
    FILE *fp = fopen(filename, "wb");
    if (fp == NULL) {
        fprintf(stderr, "Error: Cannot open file '%s' for writing\n", filename);
        return false;
    }
    
    size_t bytes_written = fwrite(content, 1, length, fp);
    fclose(fp);
    
    if (bytes_written != length) {
        fprintf(stderr, "Error: Could not write entire file '%s'\n", filename);
        return false;
    }
    
    return true;
}

/*
 * =============================================================================
 * String Utility Functions
 * =============================================================================
 */

/**
 * Trim trailing control characters from a string (in place).
 * Removes characters like \x00, \x01, \x02, \x03.
 */
void trim_control_chars(char *str) {
    if (str == NULL) {
        return;
    }
    
    size_t len = strlen(str);
    while (len > 0 && (unsigned char)str[len - 1] < 0x20) {
        str[--len] = '\0';
    }
}
