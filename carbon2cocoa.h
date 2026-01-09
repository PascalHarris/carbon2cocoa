/*
 * carbon2cocoa.h
 * 
 * Carbon XIB/NIB to Cocoa XIB Converter
 * 
 * This header defines the data structures and function prototypes for
 * converting legacy Carbon HIToolbox Interface Builder files (.xib and .nib)
 * to modern Cocoa format that can be opened in current versions of Xcode.
 * 
 * Supported input formats:
 *   - Carbon XIB files (com.apple.InterfaceBuilder3.Carbon.XIB)
 *   - Carbon NIB packages (containing objects.xib with IBCarbonFramework)
 * 
 * Copyright (c) 2025 Pascal Harris, 45RPM Software
 * Licensed under the MIT License
 */

#ifndef CARBON2COCOA_H
#define CARBON2COCOA_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>

/*
 * =============================================================================
 * Input Format Enumeration
 * =============================================================================
 */
typedef enum {
    FORMAT_UNKNOWN = 0,
    FORMAT_CARBON_XIB,      /* Modern Carbon XIB (IBHIWindowTemplate) */
    FORMAT_CARBON_NIB       /* Legacy Carbon NIB (IBCarbonWindow) */
} InputFormat;

/*
 * =============================================================================
 * Configuration Constants
 * =============================================================================
 */

#define MAX_TITLE_LENGTH      1024    /* Maximum length for titles/labels */
#define MAX_CHILDREN          256     /* Maximum child elements per container */
#define MAX_MENU_ITEMS        64      /* Maximum items per menu */
#define MAX_WINDOWS           32      /* Maximum windows in document */
#define MAX_MENUS             16      /* Maximum top-level menus */
#define MAX_CONTROLS          512     /* Maximum controls per window */
#define MAX_ATTR_VALUE        256     /* Maximum XML attribute value length */
#define INITIAL_BUFFER_SIZE   4096    /* Initial size for dynamic buffers */

/*
 * =============================================================================
 * Control Type Enumeration
 * =============================================================================
 * 
 * Maps Carbon HIToolbox control classes to their Cocoa equivalents:
 *   IBHIButton     -> NSButton (push style)
 *   IBHICheckBox   -> NSButton (checkbox style)
 *   IBHIStaticText -> NSTextField (label, non-editable)
 *   IBHIEditText   -> NSTextField (editable)
 *   IBHISlider     -> NSSlider
 *   IBHISeparator  -> NSBox (separator style)
 *   IBHIPopUpMenu  -> NSPopUpButton
 */
typedef enum {
    CTRL_UNKNOWN = 0,
    CTRL_BUTTON,
    CTRL_CHECKBOX,
    CTRL_LABEL,
    CTRL_TEXTFIELD,
    CTRL_SLIDER,
    CTRL_SEPARATOR,
    CTRL_POPUP
} ControlType;

/*
 * =============================================================================
 * Rectangle Structure
 * =============================================================================
 * Represents a frame rectangle with origin (x, y) and size (width, height).
 * Used for both window content rects and control frames.
 */
typedef struct {
    int x;
    int y;
    int width;
    int height;
} Rect;

/*
 * =============================================================================
 * Menu Item Structure
 * =============================================================================
 * Represents a single menu item, which may contain a submenu.
 */
typedef struct MenuItem MenuItem;
typedef struct Menu Menu;

struct MenuItem {
    char        title[MAX_TITLE_LENGTH];
    char        key_equivalent[8];      /* Keyboard shortcut (e.g., "n", "s") */
    bool        is_separator;           /* True if this is a separator line */
    Menu        *submenu;               /* Pointer to submenu, or NULL */
};

/*
 * =============================================================================
 * Menu Structure
 * =============================================================================
 * Represents a menu containing multiple menu items.
 */
struct Menu {
    char        title[MAX_TITLE_LENGTH];
    char        name[MAX_TITLE_LENGTH]; /* Internal name (e.g., "_NSMainMenu") */
    MenuItem    items[MAX_MENU_ITEMS];
    int         item_count;
};

/*
 * =============================================================================
 * Popup Menu Item Structure
 * =============================================================================
 * Simplified menu item for popup button menus.
 */
typedef struct {
    char title[MAX_TITLE_LENGTH];
} PopupItem;

/*
 * =============================================================================
 * Control Structure
 * =============================================================================
 * Represents a UI control within a window's content view.
 */
typedef struct {
    ControlType type;
    Rect        frame;
    char        title[MAX_TITLE_LENGTH];
    bool        enabled;
    bool        hidden;
    
    /* Type-specific properties */
    union {
        struct {
            bool state;             /* Checkbox: checked state */
        } checkbox;
        struct {
            int button_type;        /* Button: 0=push, 1=default, 2=cancel */
        } button;
        struct {
            int min_value;
            int max_value;
            int value;
        } slider;
        struct {
            PopupItem items[MAX_MENU_ITEMS];
            int item_count;
        } popup;
    } props;
} Control;

/*
 * =============================================================================
 * Window Structure
 * =============================================================================
 * Represents a window with its properties and contained controls.
 */
typedef struct {
    char        title[MAX_TITLE_LENGTH];
    Rect        frame;                  /* Window position and size */
    Rect        content_size;           /* Content view size */
    bool        has_close_box;
    bool        has_collapse_box;
    bool        resizable;
    Control     controls[MAX_CONTROLS];
    int         control_count;
} Window;

/*
 * =============================================================================
 * Document Structure
 * =============================================================================
 * Root structure representing the entire XIB document.
 */
typedef struct {
    Window      windows[MAX_WINDOWS];
    int         window_count;
    Menu        menus[MAX_MENUS];
    int         menu_count;
} Document;

/*
 * =============================================================================
 * Dynamic String Buffer
 * =============================================================================
 * Growable string buffer for building output XML.
 */
typedef struct {
    char    *data;
    size_t  length;
    size_t  capacity;
} StringBuffer;

/*
 * =============================================================================
 * XML Parser State
 * =============================================================================
 * Simple streaming XML parser state.
 */
typedef struct {
    const char  *input;         /* Input XML string */
    size_t      pos;            /* Current position */
    size_t      length;         /* Total input length */
} XMLParser;

/*
 * =============================================================================
 * Function Prototypes - String Buffer Operations
 * =============================================================================
 */

/**
 * Initialize a string buffer with default capacity.
 * @param buf Pointer to StringBuffer to initialize
 * @return true on success, false on allocation failure
 */
bool strbuf_init(StringBuffer *buf);

/**
 * Free resources associated with a string buffer.
 * @param buf Pointer to StringBuffer to free
 */
void strbuf_free(StringBuffer *buf);

/**
 * Append a string to the buffer, growing if necessary.
 * @param buf Pointer to StringBuffer
 * @param str String to append
 * @return true on success, false on allocation failure
 */
bool strbuf_append(StringBuffer *buf, const char *str);

/**
 * Append a formatted string to the buffer.
 * @param buf Pointer to StringBuffer
 * @param fmt Printf-style format string
 * @return true on success, false on failure
 */
bool strbuf_appendf(StringBuffer *buf, const char *fmt, ...);

/*
 * =============================================================================
 * Function Prototypes - Base64 Decoding
 * =============================================================================
 */

/**
 * Decode a base64-encoded string, handling truncated Carbon XIB strings.
 * @param input Base64-encoded input string
 * @param output Buffer to receive decoded output
 * @param output_size Size of output buffer
 * @return true on success, false on failure
 */
bool base64_decode(const char *input, char *output, size_t output_size);

/*
 * =============================================================================
 * Function Prototypes - XML Parsing
 * =============================================================================
 */

/**
 * Initialize XML parser with input string.
 * @param parser Pointer to XMLParser to initialize
 * @param input XML input string
 * @param length Length of input string
 */
void xml_parser_init(XMLParser *parser, const char *input, size_t length);

/**
 * Find and extract an attribute value from an XML tag.
 * @param tag_start Pointer to start of tag
 * @param tag_end Pointer to end of tag
 * @param attr_name Name of attribute to find
 * @param value Buffer to receive attribute value
 * @param value_size Size of value buffer
 * @return true if attribute found, false otherwise
 */
bool xml_get_attribute(const char *tag_start, const char *tag_end,
                       const char *attr_name, char *value, size_t value_size);

/**
 * Get text content between current position and closing tag.
 * @param parser XML parser state
 * @param content Buffer to receive content
 * @param content_size Size of content buffer
 * @return true on success, false on failure
 */
bool xml_get_content(XMLParser *parser, char *content, size_t content_size);

/*
 * =============================================================================
 * Function Prototypes - Carbon XIB Parsing
 * =============================================================================
 */

/**
 * Detect the input format of an XML file.
 * @param input XML content
 * @param length Length of input
 * @return Detected format (FORMAT_CARBON_XIB, FORMAT_CARBON_NIB, or FORMAT_UNKNOWN)
 */
InputFormat detect_input_format(const char *input, size_t length);

/**
 * Parse a Carbon XIB file and populate a Document structure.
 * @param input XML content of the Carbon XIB file
 * @param length Length of input
 * @param doc Pointer to Document structure to populate
 * @return true on success, false on parse error
 */
bool parse_carbon_xib(const char *input, size_t length, Document *doc);

/**
 * Parse a Carbon NIB objects.xib file and populate a Document structure.
 * @param input XML content of the objects.xib file
 * @param length Length of input
 * @param doc Pointer to Document structure to populate
 * @return true on success, false on parse error
 */
bool parse_carbon_nib(const char *input, size_t length, Document *doc);

/**
 * Parse a Carbon window template element.
 * @param parser XML parser positioned at window element
 * @param window Pointer to Window structure to populate
 * @return true on success, false on error
 */
bool parse_window(XMLParser *parser, Window *window);

/**
 * Parse a Carbon menu element.
 * @param parser XML parser positioned at menu element
 * @param menu Pointer to Menu structure to populate
 * @return true on success, false on error
 */
bool parse_menu(XMLParser *parser, Menu *menu);

/**
 * Parse a Carbon menu item element.
 * @param parser XML parser positioned at menu item element
 * @param item Pointer to MenuItem structure to populate
 * @return true on success, false on error
 */
bool parse_menu_item(XMLParser *parser, MenuItem *item);

/**
 * Parse a Carbon control element.
 * @param parser XML parser positioned at control element
 * @param control Pointer to Control structure to populate
 * @return true on success, false on error
 */
bool parse_control(XMLParser *parser, Control *control);

/*
 * =============================================================================
 * Function Prototypes - Cocoa XIB Generation
 * =============================================================================
 */

/**
 * Generate Cocoa XIB XML from a parsed Document.
 * @param doc Pointer to parsed Document structure
 * @param output StringBuffer to receive generated XML
 * @return true on success, false on error
 */
bool generate_cocoa_xib(const Document *doc, StringBuffer *output);

/**
 * Generate XML for a Cocoa window.
 * @param window Pointer to Window structure
 * @param output StringBuffer to append to
 * @param id_counter Pointer to ID counter for generating unique IDs
 * @return true on success, false on error
 */
bool generate_window_xml(const Window *window, StringBuffer *output, 
                         uint32_t *id_counter);

/**
 * Generate XML for a Cocoa menu.
 * @param menu Pointer to Menu structure
 * @param output StringBuffer to append to
 * @param indent Indentation level
 * @param id_counter Pointer to ID counter
 * @return true on success, false on error
 */
bool generate_menu_xml(const Menu *menu, StringBuffer *output, 
                       int indent, uint32_t *id_counter);

/**
 * Generate XML for a Cocoa control.
 * @param control Pointer to Control structure
 * @param output StringBuffer to append to
 * @param indent Indentation level
 * @param id_counter Pointer to ID counter
 * @return true on success, false on error
 */
bool generate_control_xml(const Control *control, StringBuffer *output,
                          int indent, uint32_t *id_counter);

/*
 * =============================================================================
 * Function Prototypes - Utility Functions
 * =============================================================================
 */

/**
 * Escape special XML characters in a string.
 * @param input Input string
 * @param output Buffer for escaped output
 * @param output_size Size of output buffer
 */
void xml_escape(const char *input, char *output, size_t output_size);

/**
 * Parse a frame string like "{{x, y}, {w, h}}" into a Rect.
 * @param frame_str Frame string to parse
 * @param rect Pointer to Rect to populate
 * @return true on success, false on parse error
 */
bool parse_frame_string(const char *frame_str, Rect *rect);

/**
 * Parse a size string like "{w, h}" into width/height of a Rect.
 * @param size_str Size string to parse
 * @param rect Pointer to Rect to populate (only width/height set)
 * @return true on success, false on parse error
 */
bool parse_size_string(const char *size_str, Rect *rect);

/**
 * Read entire file into memory.
 * @param filename Path to file
 * @param length Pointer to receive file length
 * @return Allocated buffer containing file contents, or NULL on error
 */
char *read_file(const char *filename, size_t *length);

/**
 * Write string to file.
 * @param filename Path to file
 * @param content Content to write
 * @param length Length of content
 * @return true on success, false on error
 */
bool write_file(const char *filename, const char *content, size_t length);

#endif /* CARBON2COCOA_H */
