/*
 * xmlparser.c
 * 
 * Simple streaming XML parser for Carbon XIB files.
 * 
 * This is not a full XML parser - it's specifically designed to handle
 * the structure of Carbon Interface Builder XIB files, which use a
 * consistent and predictable format.
 * 
 * Copyright (c) 2025 Pascal Harris, 45RPM Software
 * Licensed under the MIT License
 */

#include "carbon2cocoa.h"
#include <ctype.h>

/* Forward declaration for trim function */
void trim_control_chars(char *str);

/*
 * =============================================================================
 * Parser Initialization
 * =============================================================================
 */

/**
 * Initialize XML parser with input string.
 */
void xml_parser_init(XMLParser *parser, const char *input, size_t length) {
    parser->input = input;
    parser->pos = 0;
    parser->length = length;
}

/*
 * =============================================================================
 * Helper Functions
 * =============================================================================
 */

/**
 * Skip whitespace in the input.
 */
static void skip_whitespace(XMLParser *parser) {
    while (parser->pos < parser->length && 
           isspace((unsigned char)parser->input[parser->pos])) {
        parser->pos++;
    }
}

/**
 * Check if we're at the end of input.
 */
static bool at_end(const XMLParser *parser) {
    return parser->pos >= parser->length;
}

/**
 * Find the next occurrence of a string.
 * Returns pointer to the found string, or NULL if not found.
 */
static const char *find_string(const XMLParser *parser, const char *needle) {
    if (at_end(parser)) {
        return NULL;
    }
    
    const char *result = strstr(parser->input + parser->pos, needle);
    if (result != NULL && (size_t)(result - parser->input) < parser->length) {
        return result;
    }
    return NULL;
}

/**
 * Find the next occurrence of a character.
 */
static const char *find_char(const XMLParser *parser, char c) {
    const char *ptr = parser->input + parser->pos;
    const char *end = parser->input + parser->length;
    
    while (ptr < end) {
        if (*ptr == c) {
            return ptr;
        }
        ptr++;
    }
    return NULL;
}

/*
 * =============================================================================
 * Attribute Extraction
 * =============================================================================
 */

/**
 * Find and extract an attribute value from an XML tag.
 * 
 * Given a tag like: <object class="IBHIButton" id="123">
 * We can extract: attr_name="class" -> value="IBHIButton"
 */
bool xml_get_attribute(const char *tag_start, const char *tag_end,
                       const char *attr_name, char *value, size_t value_size) {
    if (tag_start == NULL || tag_end == NULL || attr_name == NULL ||
        value == NULL || value_size == 0) {
        return false;
    }
    
    value[0] = '\0';
    
    /* Build search pattern: attr_name=" */
    size_t attr_len = strlen(attr_name);
    
    /* Search for the attribute */
    const char *ptr = tag_start;
    while (ptr < tag_end) {
        /* Find potential attribute start */
        ptr = strstr(ptr, attr_name);
        if (ptr == NULL || ptr >= tag_end) {
            return false;
        }
        
        /* Verify it's a proper attribute (preceded by space, followed by =") */
        if (ptr > tag_start && !isspace((unsigned char)*(ptr - 1))) {
            ptr += attr_len;
            continue;
        }
        
        ptr += attr_len;
        
        /* Skip optional whitespace and check for = */
        while (ptr < tag_end && isspace((unsigned char)*ptr)) {
            ptr++;
        }
        
        if (ptr >= tag_end || *ptr != '=') {
            continue;
        }
        ptr++;
        
        /* Skip whitespace after = */
        while (ptr < tag_end && isspace((unsigned char)*ptr)) {
            ptr++;
        }
        
        /* Check for opening quote */
        if (ptr >= tag_end || (*ptr != '"' && *ptr != '\'')) {
            continue;
        }
        
        char quote = *ptr;
        ptr++;
        
        /* Find closing quote and copy value */
        const char *value_start = ptr;
        while (ptr < tag_end && *ptr != quote) {
            ptr++;
        }
        
        if (ptr >= tag_end) {
            return false;
        }
        
        size_t value_len = (size_t)(ptr - value_start);
        if (value_len >= value_size) {
            value_len = value_size - 1;
        }
        
        memcpy(value, value_start, value_len);
        value[value_len] = '\0';
        return true;
    }
    
    return false;
}

/*
 * =============================================================================
 * Content Extraction
 * =============================================================================
 */

/**
 * Get text content up to the next '<' character.
 * Handles base64-encoded content (type="base64-UTF8" attribute).
 */
bool xml_get_content(XMLParser *parser, char *content, size_t content_size){
    if (at_end(parser) || content == NULL || content_size == 0) {
        return false;
    }
    
    content[0] = '\0';
    
    /* Find the end of content (next '<') */
    const char *start = parser->input + parser->pos;
    const char *end = find_char(parser, '<');
    
    if (end == NULL) {
        end = parser->input + parser->length;
    }
    
    size_t len = (size_t)(end - start);
    if (len == 0) {
        return true;  /* Empty content is valid */
    }
    
    if (len >= content_size) {
        len = content_size - 1;
    }
    
    memcpy(content, start, len);
    content[len] = '\0';
    
    /* Update parser position */
    parser->pos = (size_t)(end - parser->input);
    
    return true;
}

/*
 * =============================================================================
 * Element Finding Functions
 * =============================================================================
 */

/**
 * Find the next element with a specific class attribute.
 * Returns true if found and positions parser at the opening tag.
 */
bool xml_find_element_by_class(XMLParser *parser, const char *class_name) {
    char search_pattern[256];
    snprintf(search_pattern, sizeof(search_pattern), "class=\"%s\"", class_name);
    
    const char *found = find_string(parser, search_pattern);
    if (found == NULL) {
        return false;
    }
    
    /* Back up to find the opening '<' */
    const char *tag_start = found;
    while (tag_start > parser->input && *tag_start != '<') {
        tag_start--;
    }
    
    if (*tag_start != '<') {
        return false;
    }
    
    parser->pos = (size_t)(tag_start - parser->input);
    return true;
}

/**
 * Find the next element with a specific key attribute.
 */
bool xml_find_element_by_key(XMLParser *parser, const char *key_name) {
    char search_pattern[256];
    snprintf(search_pattern, sizeof(search_pattern), "key=\"%s\"", key_name);
    
    const char *found = find_string(parser, search_pattern);
    if (found == NULL) {
        return false;
    }
    
    /* Back up to find the opening '<' */
    const char *tag_start = found;
    while (tag_start > parser->input && *tag_start != '<') {
        tag_start--;
    }
    
    if (*tag_start != '<') {
        return false;
    }
    
    parser->pos = (size_t)(tag_start - parser->input);
    return true;
}

/**
 * Get the current tag's bounds (from '<' to '>').
 * Returns pointers to start and end of the tag.
 */
bool xml_get_tag_bounds(const XMLParser *parser, const char **start, const char **end) {
    if (at_end(parser)) {
        return false;
    }
    
    const char *ptr = parser->input + parser->pos;
    
    /* Find start of tag */
    while (ptr < parser->input + parser->length && *ptr != '<') {
        ptr++;
    }
    
    if (ptr >= parser->input + parser->length) {
        return false;
    }
    
    *start = ptr;
    
    /* Find end of tag */
    ptr++;
    while (ptr < parser->input + parser->length && *ptr != '>') {
        ptr++;
    }
    
    if (ptr >= parser->input + parser->length) {
        return false;
    }
    
    *end = ptr + 1;  /* Include the '>' */
    return true;
}

/**
 * Skip past the current element (including nested children) to the closing tag.
 */
bool xml_skip_element(XMLParser *parser) {
    const char *tag_start, *tag_end;
    
    if (!xml_get_tag_bounds(parser, &tag_start, &tag_end)) {
        return false;
    }
    
    /* Check if it's a self-closing tag */
    if (*(tag_end - 2) == '/' || *(tag_end - 2) == '?') {
        parser->pos = (size_t)(tag_end - parser->input);
        return true;
    }
    
    /* Get the element name */
    const char *name_start = tag_start + 1;
    const char *name_end = name_start;
    while (name_end < tag_end && !isspace((unsigned char)*name_end) && *name_end != '>') {
        name_end++;
    }
    
    size_t name_len = (size_t)(name_end - name_start);
    if (name_len == 0 || name_len >= 256) {
        return false;
    }
    
    char element_name[256];
    memcpy(element_name, name_start, name_len);
    element_name[name_len] = '\0';
    
    /* Build closing tag pattern */
    char closing_tag[268];
    snprintf(closing_tag, sizeof(closing_tag), "</%s>", element_name);
    
    /* Search for closing tag, handling nested elements */
    int depth = 1;
    parser->pos = (size_t)(tag_end - parser->input);
    
    char opening_tag[268];
    snprintf(opening_tag, sizeof(opening_tag), "<%s", element_name);
    size_t opening_len = strlen(opening_tag);
    
    while (depth > 0 && !at_end(parser)) {
        const char *next_open = find_string(parser, opening_tag);
        const char *next_close = find_string(parser, closing_tag);
        
        if (next_close == NULL) {
            /* No closing tag found - error */
            return false;
        }
        
        if (next_open != NULL && next_open < next_close) {
            /* Found another opening tag first - check if it's a proper element start */
            char after = *(next_open + opening_len);
            if (isspace((unsigned char)after) || after == '>' || after == '/') {
                depth++;
            }
            parser->pos = (size_t)(next_open - parser->input) + 1;
        } else {
            /* Found closing tag */
            depth--;
            parser->pos = (size_t)(next_close - parser->input) + strlen(closing_tag);
        }
    }
    
    return true;
}

/**
 * Extract the value of a child element with a specific key.
 * This looks for patterns like: <string key="title">value</string>
 */
bool xml_get_child_value(const char *parent_start, const char *parent_end,
                         const char *key_name, const char *expected_tag,
                         char *value, size_t value_size, bool *is_base64) {
    if (value != NULL && value_size > 0) {
        value[0] = '\0';
    }
    if (is_base64 != NULL) {
        *is_base64 = false;
    }
    
    /* Build search pattern */
    char pattern[256];
    snprintf(pattern, sizeof(pattern), "key=\"%s\"", key_name);
    
    /* Find the element with this key */
    const char *found = strstr(parent_start, pattern);
    if (found == NULL || found >= parent_end) {
        return false;
    }
    
    /* Back up to find the tag start */
    const char *tag_start = found;
    while (tag_start > parent_start && *tag_start != '<') {
        tag_start--;
    }
    
    if (*tag_start != '<') {
        return false;
    }
    
    /* Find tag end */
    const char *tag_end = found;
    while (tag_end < parent_end && *tag_end != '>') {
        tag_end++;
    }
    
    if (tag_end >= parent_end) {
        return false;
    }
    tag_end++;  /* Include '>' */
    
    /* Check if it's the expected tag type */
    if (expected_tag != NULL) {
        size_t expected_len = strlen(expected_tag);
        if (strncmp(tag_start + 1, expected_tag, expected_len) != 0) {
            return false;
        }
    }
    
    /* Check for base64 encoding */
    if (is_base64 != NULL) {
        *is_base64 = (strstr(tag_start, "type=\"base64-UTF8\"") != NULL &&
                      strstr(tag_start, "type=\"base64-UTF8\"") < tag_end);
    }
    
    /* Check for self-closing tag (nil element) */
    if (*(tag_end - 2) == '/') {
        return true;  /* Value is empty */
    }
    
    /* Extract content between tags */
    const char *content_start = tag_end;
    const char *content_end = content_start;
    
    /* Find the closing tag */
    while (content_end < parent_end && *content_end != '<') {
        content_end++;
    }
    
    if (value != NULL && value_size > 0) {
        size_t content_len = (size_t)(content_end - content_start);
        if (content_len >= value_size) {
            content_len = value_size - 1;
        }
        memcpy(value, content_start, content_len);
        value[content_len] = '\0';
    }
    
    return true;
}
