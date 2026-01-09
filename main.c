/*
 * main.c
 * 
 * Carbon to Cocoa XIB Converter - Main Entry Point
 * 
 * This command-line tool converts legacy Carbon HIToolbox Interface Builder
 * files (.xib and .nib) to modern Cocoa format that can be opened and edited
 * in current versions of Xcode.
 * 
 * Usage: carbon2cocoa <input.xib|input.nib> [output.xib]
 * 
 * If output file is not specified, the output will be written to
 * <input_basename>_cocoa.xib
 * 
 * Copyright (c) 2025 Pascal Harris, 45RPM Software
 * Licensed under the MIT License
 */

#include "carbon2cocoa.h"
#include <string.h>
#include <sys/stat.h>

#define VERSION "1.1.0"

/**
 * Print usage information.
 */
static void print_usage(const char *program_name) {
    fprintf(stderr, "Carbon to Cocoa XIB Converter v%s\n\n", VERSION);
    fprintf(stderr, "Usage: %s <input.xib|input.nib> [output.xib]\n\n", program_name);
    fprintf(stderr, "Converts Carbon HIToolbox XIB/NIB files to modern Cocoa format.\n\n");
    fprintf(stderr, "Supported input formats:\n");
    fprintf(stderr, "  .xib    Carbon XIB file (com.apple.InterfaceBuilder3.Carbon.XIB)\n");
    fprintf(stderr, "  .nib    Carbon NIB package (directory containing objects.xib)\n\n");
    fprintf(stderr, "Arguments:\n");
    fprintf(stderr, "  input       Input Carbon XIB file or NIB package\n");
    fprintf(stderr, "  output.xib  Output Cocoa XIB file (optional)\n");
    fprintf(stderr, "              Default: <input_basename>_cocoa.xib\n\n");
    fprintf(stderr, "Examples:\n");
    fprintf(stderr, "  %s main.xib\n", program_name);
    fprintf(stderr, "  %s main.nib\n", program_name);
    fprintf(stderr, "  %s main.xib main_modern.xib\n", program_name);
}

/**
 * Check if a path is a directory.
 */
static bool is_directory(const char *path) {
    struct stat st;
    if (stat(path, &st) == 0) {
        return S_ISDIR(st.st_mode);
    }
    return false;
}

/**
 * Generate default output filename from input filename.
 * Handles both .xib and .nib extensions.
 */
static void generate_output_filename(const char *input, char *output, size_t output_size) {
    size_t input_len = strlen(input);
    
    /* Remove trailing slash if present (for .nib directories) */
    while (input_len > 0 && input[input_len - 1] == '/') {
        input_len--;
    }
    
    /* Check for .xib extension */
    if (input_len > 4 && strncmp(input + input_len - 4, ".xib", 4) == 0) {
        size_t base_len = input_len - 4;
        if (base_len + 11 < output_size) {
            memcpy(output, input, base_len);
            strcpy(output + base_len, "_cocoa.xib");
            return;
        }
    }
    
    /* Check for .nib extension */
    if (input_len > 4 && strncmp(input + input_len - 4, ".nib", 4) == 0) {
        size_t base_len = input_len - 4;
        if (base_len + 11 < output_size) {
            memcpy(output, input, base_len);
            strcpy(output + base_len, "_cocoa.xib");
            return;
        }
    }
    
    /* Fallback: append _cocoa.xib */
    snprintf(output, output_size, "%.*s_cocoa.xib", (int)input_len, input);
}

/**
 * Main entry point.
 */
int main(int argc, char *argv[]) {
    const char *input_path;
    char input_file[2048];
    char output_file[1024];
    char *input_data = NULL;
    size_t input_length;
    Document *doc = NULL;
    StringBuffer output;
    InputFormat format;
    int result = 0;
    
    /* Parse command line arguments */
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }
    
    /* Handle help flag */
    if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
        print_usage(argv[0]);
        return 0;
    }
    
    /* Handle version flag */
    if (strcmp(argv[1], "-v") == 0 || strcmp(argv[1], "--version") == 0) {
        printf("carbon2cocoa version %s\n", VERSION);
        return 0;
    }
    
    input_path = argv[1];
    
    /* Determine the actual input file */
    if (is_directory(input_path)) {
        /* It's a .nib package - look for objects.xib inside */
        size_t path_len = strlen(input_path);
        while (path_len > 0 && input_path[path_len - 1] == '/') {
            path_len--;
        }
        snprintf(input_file, sizeof(input_file), "%.*s/objects.xib", 
                (int)path_len, input_path);
        
        /* Check if objects.xib exists */
        struct stat st;
        if (stat(input_file, &st) != 0) {
            fprintf(stderr, "Error: Cannot find objects.xib in NIB package '%s'\n", 
                    input_path);
            return 1;
        }
        
        printf("NIB package detected: %s\n", input_path);
    } else {
        strncpy(input_file, input_path, sizeof(input_file) - 1);
        input_file[sizeof(input_file) - 1] = '\0';
    }
    
    /* Determine output filename */
    if (argc >= 3) {
        strncpy(output_file, argv[2], sizeof(output_file) - 1);
        output_file[sizeof(output_file) - 1] = '\0';
    } else {
        generate_output_filename(input_path, output_file, sizeof(output_file));
    }
    
    /* Read input file */
    printf("Reading: %s\n", input_file);
    input_data = read_file(input_file, &input_length);
    if (input_data == NULL) {
        return 1;
    }
    
    /* Detect input format */
    format = detect_input_format(input_data, input_length);
    
    switch (format) {
        case FORMAT_CARBON_XIB:
            printf("Format: Carbon XIB (modern)\n");
            break;
        case FORMAT_CARBON_NIB:
            printf("Format: Carbon NIB (legacy)\n");
            break;
        default:
            fprintf(stderr, "Error: Unknown or unsupported input format\n");
            fprintf(stderr, "       Expected Carbon XIB or NIB file\n");
            free(input_data);
            return 1;
    }
    
    /* Initialize output buffer */
    memset(&output, 0, sizeof(output));
    if (!strbuf_init(&output)) {
        fprintf(stderr, "Error: Failed to allocate output buffer\n");
        free(input_data);
        return 1;
    }
    
    /* Allocate document on heap */
    doc = calloc(1, sizeof(Document));
    if (doc == NULL) {
        fprintf(stderr, "Error: Failed to allocate document structure\n");
        strbuf_free(&output);
        free(input_data);
        return 1;
    }
    
    /* Parse input file based on detected format */
    printf("Parsing...\n");
    
    bool parse_ok = false;
    if (format == FORMAT_CARBON_XIB) {
        parse_ok = parse_carbon_xib(input_data, input_length, doc);
    } else if (format == FORMAT_CARBON_NIB) {
        parse_ok = parse_carbon_nib(input_data, input_length, doc);
    }
    
    if (!parse_ok) {
        fprintf(stderr, "Error: Failed to parse input file\n");
        result = 1;
        goto cleanup;
    }
    
    printf("  Found %d window(s)\n", doc->window_count);
    printf("  Found %d menu(s)\n", doc->menu_count);
    
    /* Print window details */
    for (int i = 0; i < doc->window_count; i++) {
        printf("    Window: \"%s\" (%d controls)\n", 
               doc->windows[i].title,
               doc->windows[i].control_count);
    }
    
    /* Generate Cocoa XIB */
    printf("Generating Cocoa XIB...\n");
    if (!generate_cocoa_xib(doc, &output)) {
        fprintf(stderr, "Error: Failed to generate Cocoa XIB\n");
        result = 1;
        goto cleanup;
    }
    
    /* Write output file */
    printf("Writing: %s\n", output_file);
    if (!write_file(output_file, output.data, output.length)) {
        result = 1;
        goto cleanup;
    }
    
    printf("Conversion complete!\n");
    printf("  Output size: %zu bytes\n", output.length);
    
cleanup:
    /* Free submenu memory */
    if (doc != NULL) {
        for (int i = 0; i < doc->menu_count; i++) {
            for (int j = 0; j < doc->menus[i].item_count; j++) {
                if (doc->menus[i].items[j].submenu != NULL) {
                    free(doc->menus[i].items[j].submenu);
                }
            }
        }
        free(doc);
    }
    
    strbuf_free(&output);
    free(input_data);
    
    return result;
}
