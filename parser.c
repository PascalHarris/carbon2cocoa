/*
 * parser.c
 * 
 * Carbon XIB file parser.
 * 
 * This module parses the XML structure of Carbon HIToolbox Interface Builder
 * files and extracts window, menu, and control definitions into the Document
 * data structure.
 * 
 * Carbon XIB files use a specific XML format with classes like:
 *   - IBHIWindowTemplate: Window definitions
 *   - IBHIRootControl: Content view container
 *   - IBHIButton, IBHICheckBox, etc.: UI controls
 *   - IBHIMenu, IBHIMenuItem: Menu definitions
 * 
 * Copyright (c) 2025 Pascal Harris, 45RPM Software
 * Licensed under the MIT License
 */

#include "carbon2cocoa.h"
#include <ctype.h>

/* Forward declarations */
extern bool xml_find_element_by_class(XMLParser *parser, const char *class_name);
extern bool xml_find_element_by_key(XMLParser *parser, const char *key_name);
extern bool xml_get_tag_bounds(const XMLParser *parser, const char **start, const char **end);
extern bool xml_skip_element(XMLParser *parser);
extern bool xml_get_child_value(const char *parent_start, const char *parent_end,
                                const char *key_name, const char *expected_tag,
                                char *value, size_t value_size, bool *is_base64);
extern void trim_control_chars(char *str);

/*
 * =============================================================================
 * Helper Functions
 * =============================================================================
 */

/**
 * Find the end of an element (the closing tag).
 * Returns pointer to character after closing tag.
 */
static const char *find_element_end(const char *start, size_t max_len) {
    if (start == NULL || *start != '<') {
        return NULL;
    }
    
    /* Get element name */
    const char *name_start = start + 1;
    const char *name_end = name_start;
    while (*name_end && !isspace((unsigned char)*name_end) && 
           *name_end != '>' && *name_end != '/') {
        name_end++;
    }
    
    size_t name_len = (size_t)(name_end - name_start);
    if (name_len == 0 || name_len >= 256) {
        return NULL;
    }
    
    char element_name[256];
    memcpy(element_name, name_start, name_len);
    element_name[name_len] = '\0';
    
    /* Find the end of opening tag */
    const char *tag_end = name_end;
    while (*tag_end && *tag_end != '>') {
        tag_end++;
    }
    if (*tag_end != '>') {
        return NULL;
    }
    
    /* Check for self-closing tag */
    if (*(tag_end - 1) == '/') {
        return tag_end + 1;
    }
    
    /* Find matching closing tag */
    char closing[268];
    snprintf(closing, sizeof(closing), "</%s>", element_name);
    size_t closing_len = strlen(closing);
    
    char opening[268];
    snprintf(opening, sizeof(opening), "<%s", element_name);
    size_t opening_len = strlen(opening);
    
    int depth = 1;
    const char *ptr = tag_end + 1;
    const char *limit = start + max_len;
    
    while (depth > 0 && ptr < limit) {
        /* Look for next tag */
        while (ptr < limit && *ptr != '<') {
            ptr++;
        }
        
        if (ptr >= limit) {
            return NULL;
        }
        
        /* Check if it's a closing tag */
        if (strncmp(ptr, closing, closing_len) == 0) {
            depth--;
            if (depth == 0) {
                return ptr + closing_len;
            }
            ptr += closing_len;
        }
        /* Check if it's an opening tag of same type */
        else if (strncmp(ptr, opening, opening_len) == 0) {
            char after = *(ptr + opening_len);
            if (isspace((unsigned char)after) || after == '>' || after == '/') {
                depth++;
            }
            ptr++;
        } else {
            ptr++;
        }
    }
    
    return NULL;
}

/**
 * Get a string value with automatic base64 decoding.
 */
static void get_decoded_string(const char *start, const char *end,
                               const char *key, char *output, size_t output_size) {
    char raw_value[MAX_TITLE_LENGTH];
    bool is_base64 = false;
    
    output[0] = '\0';
    
    if (xml_get_child_value(start, end, key, "string", raw_value, sizeof(raw_value), &is_base64)) {
        if (is_base64 && raw_value[0] != '\0') {
            if (!base64_decode(raw_value, output, output_size)) {
                /* Fallback to raw value if decode fails */
                strncpy(output, raw_value, output_size - 1);
                output[output_size - 1] = '\0';
            }
        } else {
            strncpy(output, raw_value, output_size - 1);
            output[output_size - 1] = '\0';
        }
    }
    
    trim_control_chars(output);
}

/**
 * Get a boolean value from a reference or bool element.
 * In Carbon XIBs, ref="8" typically means false, ref="9" means true.
 */
static bool get_bool_value(const char *start, const char *end, 
                           const char *key, bool default_value) {
    /* Look for the key attribute */
    char pattern[256];
    snprintf(pattern, sizeof(pattern), "key=\"%s\"", key);
    
    const char *found = strstr(start, pattern);
    if (found == NULL || found >= end) {
        return default_value;
    }
    
    /* Back up to tag start */
    const char *tag_start = found;
    while (tag_start > start && *tag_start != '<') {
        tag_start--;
    }
    
    /* Check tag type */
    if (strncmp(tag_start, "<reference", 10) == 0) {
        /* Look for ref attribute */
        char ref_value[32];
        const char *tag_end = found;
        while (tag_end < end && *tag_end != '>') tag_end++;
        
        if (xml_get_attribute(tag_start, tag_end, "ref", ref_value, sizeof(ref_value))) {
            return strcmp(ref_value, "9") == 0;
        }
    } else if (strncmp(tag_start, "<bool", 5) == 0) {
        /* Look for text content */
        const char *content_start = found;
        while (content_start < end && *content_start != '>') content_start++;
        content_start++;
        
        if (strncmp(content_start, "YES", 3) == 0) {
            return true;
        } else if (strncmp(content_start, "NO", 2) == 0) {
            return false;
        }
    } else if (strncmp(tag_start, "<integer", 8) == 0) {
        char value_str[32];
        const char *tag_end = found;
        while (tag_end < end && *tag_end != '>') tag_end++;
        
        if (xml_get_attribute(tag_start, tag_end, "value", value_str, sizeof(value_str))) {
            return atoi(value_str) != 0;
        }
    }
    
    return default_value;
}

/**
 * Get an integer value.
 */
static int get_int_value(const char *start, const char *end,
                         const char *key, int default_value) {
    char pattern[256];
    snprintf(pattern, sizeof(pattern), "key=\"%s\"", key);
    
    const char *found = strstr(start, pattern);
    if (found == NULL || found >= end) {
        return default_value;
    }
    
    /* Back up to tag start */
    const char *tag_start = found;
    while (tag_start > start && *tag_start != '<') {
        tag_start--;
    }
    
    /* Find tag end */
    const char *tag_end = found;
    while (tag_end < end && *tag_end != '>') tag_end++;
    
    char value_str[64];
    if (xml_get_attribute(tag_start, tag_end, "value", value_str, sizeof(value_str))) {
        return atoi(value_str);
    }
    
    /* Try text content for <int> tags */
    if (strncmp(tag_start, "<int", 4) == 0) {
        tag_end++;
        const char *content_end = tag_end;
        while (content_end < end && *content_end != '<') content_end++;
        
        size_t content_len = content_end - tag_end;
        if (content_len < sizeof(value_str)) {
            memcpy(value_str, tag_end, content_len);
            value_str[content_len] = '\0';
            return atoi(value_str);
        }
    }
    
    return default_value;
}

/*
 * =============================================================================
 * Control Parsing
 * =============================================================================
 */

/**
 * Determine control type from class name.
 */
static ControlType control_type_from_class(const char *class_name) {
    if (strcmp(class_name, "IBHIButton") == 0) {
        return CTRL_BUTTON;
    } else if (strcmp(class_name, "IBHICheckBox") == 0) {
        return CTRL_CHECKBOX;
    } else if (strcmp(class_name, "IBHIStaticText") == 0) {
        return CTRL_LABEL;
    } else if (strcmp(class_name, "IBHIEditText") == 0) {
        return CTRL_TEXTFIELD;
    } else if (strcmp(class_name, "IBHISlider") == 0) {
        return CTRL_SLIDER;
    } else if (strcmp(class_name, "IBHISeparator") == 0) {
        return CTRL_SEPARATOR;
    } else if (strcmp(class_name, "IBHIPopUpMenu") == 0) {
        return CTRL_POPUP;
    }
    return CTRL_UNKNOWN;
}

/**
 * Parse a single control element.
 */
bool parse_control(XMLParser *parser, Control *control) {
    const char *tag_start, *tag_end;
    
    if (!xml_get_tag_bounds(parser, &tag_start, &tag_end)) {
        return false;
    }
    
    /* Get class name */
    char class_name[64];
    if (!xml_get_attribute(tag_start, tag_end, "class", class_name, sizeof(class_name))) {
        return false;
    }
    
    control->type = control_type_from_class(class_name);
    if (control->type == CTRL_UNKNOWN) {
        return false;
    }
    
    /* Find element end */
    size_t remaining = parser->length - parser->pos;
    const char *elem_end = find_element_end(tag_start, remaining);
    if (elem_end == NULL) {
        return false;
    }
    
    /* Parse common properties */
    char frame_str[128];
    get_decoded_string(tag_start, elem_end, "NSFrame", frame_str, sizeof(frame_str));
    parse_frame_string(frame_str, &control->frame);
    
    get_decoded_string(tag_start, elem_end, "title", control->title, sizeof(control->title));
    control->enabled = get_bool_value(tag_start, elem_end, "enabled", true);
    control->hidden = get_bool_value(tag_start, elem_end, "hidden", false);
    
    /* Parse type-specific properties */
    switch (control->type) {
        case CTRL_CHECKBOX:
            control->props.checkbox.state = get_bool_value(tag_start, elem_end, "state", false);
            break;
            
        case CTRL_BUTTON:
            control->props.button.button_type = get_int_value(tag_start, elem_end, "buttonType", 0);
            break;
            
        case CTRL_SLIDER:
            control->props.slider.min_value = get_int_value(tag_start, elem_end, "minimumValue", 0);
            control->props.slider.max_value = get_int_value(tag_start, elem_end, "maximumValue", 100);
            control->props.slider.value = get_int_value(tag_start, elem_end, "initialValue", 50);
            break;
            
        case CTRL_POPUP:
            /* TODO: Parse popup menu items */
            control->props.popup.item_count = 0;
            break;
            
        default:
            break;
    }
    
    /* Move parser past this element */
    parser->pos = (size_t)(elem_end - parser->input);
    
    return true;
}

/*
 * =============================================================================
 * Menu Parsing
 * =============================================================================
 */

/**
 * Parse a menu item element.
 */
bool parse_menu_item(XMLParser *parser, MenuItem *item) {
    const char *tag_start, *tag_end;
    
    if (!xml_get_tag_bounds(parser, &tag_start, &tag_end)) {
        return false;
    }
    
    /* Find element end */
    size_t remaining = parser->length - parser->pos;
    const char *elem_end = find_element_end(tag_start, remaining);
    if (elem_end == NULL) {
        return false;
    }
    
    /* Check for separator */
    item->is_separator = get_bool_value(tag_start, elem_end, "NSIsSeparator", false);
    
    if (item->is_separator) {
        item->title[0] = '\0';
        item->key_equivalent[0] = '\0';
        item->submenu = NULL;
    } else {
        /* Get title - prefer NSTitle over title */
        char raw_title[MAX_TITLE_LENGTH];
        bool is_base64 = false;
        
        item->title[0] = '\0';
        
        if (xml_get_child_value(tag_start, elem_end, "NSTitle", "string", 
                                raw_title, sizeof(raw_title), &is_base64)) {
            if (is_base64 && raw_title[0] != '\0') {
                base64_decode(raw_title, item->title, sizeof(item->title));
            } else {
                strncpy(item->title, raw_title, sizeof(item->title) - 1);
                item->title[sizeof(item->title) - 1] = '\0';
            }
        }
        
        if (item->title[0] == '\0') {
            get_decoded_string(tag_start, elem_end, "title", item->title, sizeof(item->title));
        }
        
        trim_control_chars(item->title);
        
        /* Get key equivalent */
        char key_str[32];
        get_decoded_string(tag_start, elem_end, "NSKeyEquiv", key_str, sizeof(key_str));
        if (key_str[0] == '\0') {
            get_decoded_string(tag_start, elem_end, "keyEquivalent", key_str, sizeof(key_str));
        }
        strncpy(item->key_equivalent, key_str, sizeof(item->key_equivalent) - 1);
        item->key_equivalent[sizeof(item->key_equivalent) - 1] = '\0';
        
        /* Check for submenu */
        item->submenu = NULL;
        const char *submenu_start = strstr(tag_start, "key=\"NSSubmenu\"");
        if (submenu_start != NULL && submenu_start < elem_end) {
            /* Back up to find the object start */
            const char *obj_start = submenu_start;
            while (obj_start > tag_start && *obj_start != '<') {
                obj_start--;
            }
            
            if (*obj_start == '<') {
                /* Parse the submenu */
                item->submenu = malloc(sizeof(Menu));
                if (item->submenu != NULL) {
                    XMLParser sub_parser;
                    xml_parser_init(&sub_parser, obj_start, (size_t)(elem_end - obj_start));
                    
                    if (!parse_menu(&sub_parser, item->submenu)) {
                        free(item->submenu);
                        item->submenu = NULL;
                    }
                }
            }
        }
    }
    
    /* Move parser past this element */
    parser->pos = (size_t)(elem_end - parser->input);
    
    return true;
}

/**
 * Parse a menu element.
 */
bool parse_menu(XMLParser *parser, Menu *menu) {
    const char *tag_start, *tag_end;
    
    if (!xml_get_tag_bounds(parser, &tag_start, &tag_end)) {
        return false;
    }
    
    /* Find element end */
    size_t remaining = parser->length - parser->pos;
    const char *elem_end = find_element_end(tag_start, remaining);
    if (elem_end == NULL) {
        return false;
    }
    
    /* Get menu title - prefer NSTitle */
    char raw_title[MAX_TITLE_LENGTH];
    bool is_base64 = false;
    
    menu->title[0] = '\0';
    
    if (xml_get_child_value(tag_start, elem_end, "NSTitle", "string",
                            raw_title, sizeof(raw_title), &is_base64)) {
        if (is_base64 && raw_title[0] != '\0') {
            base64_decode(raw_title, menu->title, sizeof(menu->title));
        } else {
            strncpy(menu->title, raw_title, sizeof(menu->title) - 1);
        }
    }
    
    if (menu->title[0] == '\0') {
        get_decoded_string(tag_start, elem_end, "title", menu->title, sizeof(menu->title));
    }
    
    trim_control_chars(menu->title);
    
    /* Get menu name (internal name like _NSMainMenu) */
    menu->name[0] = '\0';
    const char *name_search = strstr(tag_start, "key=\"NSName\"");
    if (name_search != NULL && name_search < elem_end) {
        /* Look for NS.bytes content */
        const char *bytes_key = strstr(name_search, "key=\"NS.bytes\"");
        if (bytes_key != NULL && bytes_key < elem_end) {
            const char *content_start = bytes_key;
            while (content_start < elem_end && *content_start != '>') content_start++;
            content_start++;
            
            const char *content_end = content_start;
            while (content_end < elem_end && *content_end != '<') content_end++;
            
            size_t len = (size_t)(content_end - content_start);
            if (len < sizeof(menu->name)) {
                memcpy(menu->name, content_start, len);
                menu->name[len] = '\0';
            }
        }
    }
    
    /* Parse menu items */
    menu->item_count = 0;
    
    const char *items_start = strstr(tag_start, "key=\"NSMenuItems\"");
    if (items_start != NULL && items_start < elem_end) {
        /* Find the array element */
        while (items_start < elem_end && *items_start != '<') items_start++;
        
        /* Parse each IBHIMenuItem */
        const char *search_start = items_start;
        while (menu->item_count < MAX_MENU_ITEMS) {
            const char *item_start = strstr(search_start, "class=\"IBHIMenuItem\"");
            if (item_start == NULL || item_start >= elem_end) {
                break;
            }
            
            /* Back up to tag start */
            while (item_start > search_start && *item_start != '<') {
                item_start--;
            }
            
            XMLParser item_parser;
            xml_parser_init(&item_parser, item_start, (size_t)(elem_end - item_start));
            
            if (parse_menu_item(&item_parser, &menu->items[menu->item_count])) {
                menu->item_count++;
                search_start = item_parser.input + item_parser.pos;
            } else {
                break;
            }
        }
    }
    
    /* Move parser past this element */
    parser->pos = (size_t)(elem_end - parser->input);
    
    return true;
}

/*
 * =============================================================================
 * Window Parsing
 * =============================================================================
 */

/**
 * Parse a window template element.
 */
bool parse_window(XMLParser *parser, Window *window) {
    const char *tag_start, *tag_end;
    
    if (!xml_get_tag_bounds(parser, &tag_start, &tag_end)) {
        return false;
    }
    
    /* Find element end */
    size_t remaining = parser->length - parser->pos;
    const char *elem_end = find_element_end(tag_start, remaining);
    if (elem_end == NULL) {
        return false;
    }
    
    /* Get window title */
    get_decoded_string(tag_start, elem_end, "title", window->title, sizeof(window->title));
    
    /* Get window rect */
    char rect_str[128];
    get_decoded_string(tag_start, elem_end, "windowRectAsNSRect", rect_str, sizeof(rect_str));
    parse_frame_string(rect_str, &window->frame);
    
    /* Get window properties */
    window->has_close_box = get_bool_value(tag_start, elem_end, "hasCloseBox", true);
    window->has_collapse_box = get_bool_value(tag_start, elem_end, "hasCollapseBox", true);
    window->resizable = get_bool_value(tag_start, elem_end, "resizable", false);
    
    /* Find and parse root control for content size and controls */
    window->control_count = 0;
    window->content_size.x = 0;
    window->content_size.y = 0;
    window->content_size.width = window->frame.width;
    window->content_size.height = window->frame.height;
    
    const char *root_control = strstr(tag_start, "key=\"rootControl\"");
    if (root_control != NULL && root_control < elem_end) {
        /* Back up to find object start */
        while (root_control > tag_start && *root_control != '<') {
            root_control--;
        }
        
        /* Find root control end */
        const char *rc_end = find_element_end(root_control, (size_t)(elem_end - root_control));
        if (rc_end != NULL) {
            /* Get content size from NSFrameSize */
            char size_str[64];
            get_decoded_string(root_control, rc_end, "NSFrameSize", size_str, sizeof(size_str));
            parse_size_string(size_str, &window->content_size);
            
            /* Find NSSubviews and parse controls */
            const char *subviews = strstr(root_control, "key=\"NSSubviews\"");
            if (subviews != NULL && subviews < rc_end) {
                /* Parse each control */
                const char *search = subviews;
                
                static const char *control_classes[] = {
                    "IBHIButton", "IBHICheckBox", "IBHIStaticText", 
                    "IBHIEditText", "IBHISlider", "IBHISeparator", 
                    "IBHIPopUpMenu", NULL
                };
                
                while (window->control_count < MAX_CONTROLS && search < rc_end) {
                    const char *nearest = NULL;
                    
                    /* Find the nearest control of any type */
                    for (int i = 0; control_classes[i] != NULL; i++) {
                        char pattern[64];
                        snprintf(pattern, sizeof(pattern), "class=\"%s\"", control_classes[i]);
                        
                        const char *found = strstr(search, pattern);
                        if (found != NULL && found < rc_end) {
                            if (nearest == NULL || found < nearest) {
                                nearest = found;
                            }
                        }
                    }
                    
                    if (nearest == NULL) {
                        break;
                    }
                    
                    /* Back up to tag start */
                    const char *ctrl_start = nearest;
                    while (ctrl_start > search && *ctrl_start != '<') {
                        ctrl_start--;
                    }
                    
                    XMLParser ctrl_parser;
                    xml_parser_init(&ctrl_parser, ctrl_start, (size_t)(rc_end - ctrl_start));
                    
                    if (parse_control(&ctrl_parser, &window->controls[window->control_count])) {
                        window->control_count++;
                        search = ctrl_parser.input + ctrl_parser.pos;
                    } else {
                        search = nearest + 1;
                    }
                }
            }
        }
    }
    
    /* Move parser past this element */
    parser->pos = (size_t)(elem_end - parser->input);
    
    return true;
}

/*
 * =============================================================================
 * Main Document Parser
 * =============================================================================
 */

/**
 * Parse a Carbon XIB file and populate a Document structure.
 */
bool parse_carbon_xib(const char *input, size_t length, Document *doc) {
    if (input == NULL || doc == NULL) {
        return false;
    }
    
    /* Initialize document */
    doc->window_count = 0;
    doc->menu_count = 0;
    
    /* Verify this is a Carbon XIB */
    if (strstr(input, "com.apple.InterfaceBuilder3.Carbon.XIB") == NULL) {
        fprintf(stderr, "Error: Input file is not a Carbon XIB file\n");
        return false;
    }
    
    /* Find IBDocument.RootObjects */
    const char *root_objects = strstr(input, "key=\"IBDocument.RootObjects\"");
    if (root_objects == NULL) {
        fprintf(stderr, "Error: Cannot find root objects in XIB\n");
        return false;
    }
    
    /* Find end of root objects array */
    const char *array_start = root_objects;
    while (array_start > input && *array_start != '<') {
        array_start--;
    }
    
    const char *array_end = find_element_end(array_start, length - (size_t)(array_start - input));
    if (array_end == NULL) {
        fprintf(stderr, "Error: Cannot find end of root objects\n");
        return false;
    }
    
    /* Parse windows (IBHIWindowTemplate) */
    const char *search = array_start;
    while (doc->window_count < MAX_WINDOWS) {
        const char *found = strstr(search, "class=\"IBHIWindowTemplate\"");
        if (found == NULL || found >= array_end) {
            break;
        }
        
        /* Back up to tag start */
        const char *win_start = found;
        while (win_start > search && *win_start != '<') {
            win_start--;
        }
        
        XMLParser win_parser;
        xml_parser_init(&win_parser, win_start, (size_t)(array_end - win_start));
        
        if (parse_window(&win_parser, &doc->windows[doc->window_count])) {
            doc->window_count++;
            search = win_parser.input + win_parser.pos;
        } else {
            search = found + 1;
        }
    }
    
    /* Parse main menu (IBHIMenu with name _NSMainMenu) */
    search = array_start;
    while (doc->menu_count < MAX_MENUS) {
        const char *found = strstr(search, "class=\"IBHIMenu\"");
        if (found == NULL || found >= array_end) {
            break;
        }
        
        /* Back up to tag start */
        const char *menu_start = found;
        while (menu_start > search && *menu_start != '<') {
            menu_start--;
        }
        
        XMLParser menu_parser;
        xml_parser_init(&menu_parser, menu_start, (size_t)(array_end - menu_start));
        
        if (parse_menu(&menu_parser, &doc->menus[doc->menu_count])) {
            doc->menu_count++;
            search = menu_parser.input + menu_parser.pos;
        } else {
            search = found + 1;
        }
    }
    
    return true;
}

/*
 * =============================================================================
 * Format Detection
 * =============================================================================
 */

/**
 * Detect the input format of an XML file.
 */
InputFormat detect_input_format(const char *input, size_t length) {
    (void)length;
    
    /* Check for modern Carbon XIB format */
    if (strstr(input, "com.apple.InterfaceBuilder3.Carbon.XIB") != NULL) {
        return FORMAT_CARBON_XIB;
    }
    
    /* Check for legacy Carbon NIB format (objects.xib inside .nib package) */
    if (strstr(input, "IBCarbonFramework") != NULL ||
        strstr(input, "class=\"IBCarbonWindow\"") != NULL) {
        return FORMAT_CARBON_NIB;
    }
    
    return FORMAT_UNKNOWN;
}

/*
 * =============================================================================
 * NIB Format Parsing Functions
 * =============================================================================
 * 
 * The NIB format (pre-Xcode 3) uses a different XML structure:
 *   - IBCarbonWindow instead of IBHIWindowTemplate
 *   - IBCarbonButton, IBCarbonCheckBox, etc. instead of IBHI* classes
 *   - bounds/viewFrame instead of NSFrame
 *   - Direct string elements instead of base64-encoded
 */

/**
 * Parse bounds string "top left bottom right" into a Rect.
 * NIB format uses: "top left bottom right" (different from XIB's {{x,y},{w,h}})
 */
static bool parse_nib_bounds(const char *bounds_str, Rect *rect) {
    if (bounds_str == NULL || rect == NULL) {
        return false;
    }
    
    int top, left, bottom, right;
    if (sscanf(bounds_str, "%d %d %d %d", &top, &left, &bottom, &right) == 4) {
        rect->x = left;
        rect->y = top;
        rect->width = right - left;
        rect->height = bottom - top;
        return true;
    }
    
    return false;
}

/**
 * Parse windowRect string "top left bottom right" into window position/size.
 */
static bool parse_nib_window_rect(const char *rect_str, Rect *rect) {
    if (rect_str == NULL || rect == NULL) {
        return false;
    }
    
    int top, left, bottom, right;
    if (sscanf(rect_str, "%d %d %d %d", &top, &left, &bottom, &right) == 4) {
        rect->x = left;
        rect->y = top;
        rect->width = right - left;
        rect->height = bottom - top;
        return true;
    }
    
    return false;
}

/**
 * Get a simple string value from NIB format.
 * NIB uses: <string name="key">value</string>
 */
static bool get_nib_string(const char *start, const char *end,
                           const char *key, char *value, size_t value_size) {
    char pattern[256];
    snprintf(pattern, sizeof(pattern), "name=\"%s\"", key);
    
    const char *found = strstr(start, pattern);
    if (found == NULL || found >= end) {
        value[0] = '\0';
        return false;
    }
    
    /* Find the closing > of this tag */
    const char *tag_end = found;
    while (tag_end < end && *tag_end != '>') {
        tag_end++;
    }
    if (tag_end >= end) {
        value[0] = '\0';
        return false;
    }
    tag_end++;
    
    /* Find the closing </string> or </ostype> */
    const char *content_end = strstr(tag_end, "</string>");
    if (content_end == NULL || content_end >= end) {
        content_end = strstr(tag_end, "</ostype>");
        if (content_end == NULL || content_end >= end) {
            value[0] = '\0';
            return false;
        }
    }
    
    size_t len = (size_t)(content_end - tag_end);
    if (len >= value_size) {
        len = value_size - 1;
    }
    
    memcpy(value, tag_end, len);
    value[len] = '\0';
    
    return true;
}

/**
 * Get a boolean value from NIB format.
 * NIB uses: <boolean name="key">TRUE</boolean> or FALSE
 */
static bool get_nib_bool(const char *start, const char *end,
                         const char *key, bool default_value) {
    char pattern[256];
    snprintf(pattern, sizeof(pattern), "name=\"%s\"", key);
    
    const char *found = strstr(start, pattern);
    if (found == NULL || found >= end) {
        return default_value;
    }
    
    /* Find the closing > */
    const char *tag_end = found;
    while (tag_end < end && *tag_end != '>') {
        tag_end++;
    }
    if (tag_end >= end) {
        return default_value;
    }
    tag_end++;
    
    if (strncmp(tag_end, "TRUE", 4) == 0) {
        return true;
    } else if (strncmp(tag_end, "FALSE", 5) == 0) {
        return false;
    }
    
    return default_value;
}

/**
 * Get an integer value from NIB format.
 * NIB uses: <int name="key">value</int>
 */
static int get_nib_int(const char *start, const char *end,
                       const char *key, int default_value) {
    char pattern[256];
    snprintf(pattern, sizeof(pattern), "name=\"%s\"", key);
    
    const char *found = strstr(start, pattern);
    if (found == NULL || found >= end) {
        return default_value;
    }
    
    /* Find the closing > */
    const char *tag_end = found;
    while (tag_end < end && *tag_end != '>') {
        tag_end++;
    }
    if (tag_end >= end) {
        return default_value;
    }
    tag_end++;
    
    return atoi(tag_end);
}

/**
 * Determine NIB control type from class name.
 */
static ControlType nib_control_type_from_class(const char *class_name) {
    if (strcmp(class_name, "IBCarbonButton") == 0) {
        return CTRL_BUTTON;
    } else if (strcmp(class_name, "IBCarbonCheckBox") == 0) {
        return CTRL_CHECKBOX;
    } else if (strcmp(class_name, "IBCarbonStaticText") == 0) {
        return CTRL_LABEL;
    } else if (strcmp(class_name, "IBCarbonEditText") == 0) {
        return CTRL_TEXTFIELD;
    } else if (strcmp(class_name, "IBCarbonSlider") == 0) {
        return CTRL_SLIDER;
    } else if (strcmp(class_name, "IBCarbonSeparator") == 0) {
        return CTRL_SEPARATOR;
    } else if (strcmp(class_name, "IBCarbonPopupButton") == 0) {
        return CTRL_POPUP;
    }
    return CTRL_UNKNOWN;
}

/**
 * Parse a NIB control element.
 */
static bool parse_nib_control(const char *ctrl_start, const char *ctrl_end,
                              Control *control, const char *class_name) {
    control->type = nib_control_type_from_class(class_name);
    if (control->type == CTRL_UNKNOWN) {
        return false;
    }
    
    /* Get bounds */
    char bounds_str[64];
    if (get_nib_string(ctrl_start, ctrl_end, "bounds", bounds_str, sizeof(bounds_str))) {
        parse_nib_bounds(bounds_str, &control->frame);
    } else {
        control->frame.x = 0;
        control->frame.y = 0;
        control->frame.width = 100;
        control->frame.height = 20;
    }
    
    /* Get title */
    get_nib_string(ctrl_start, ctrl_end, "title", control->title, sizeof(control->title));
    
    control->enabled = !get_nib_bool(ctrl_start, ctrl_end, "disabled", false);
    control->hidden = get_nib_bool(ctrl_start, ctrl_end, "hidden", false);
    
    /* Type-specific properties */
    switch (control->type) {
        case CTRL_CHECKBOX:
            control->props.checkbox.state = 
                (get_nib_int(ctrl_start, ctrl_end, "initialState", 0) != 0);
            break;
            
        case CTRL_BUTTON:
            control->props.button.button_type = 
                get_nib_int(ctrl_start, ctrl_end, "buttonType", 0);
            break;
            
        case CTRL_SLIDER:
            control->props.slider.min_value = 
                get_nib_int(ctrl_start, ctrl_end, "minimumValue", 0);
            control->props.slider.max_value = 
                get_nib_int(ctrl_start, ctrl_end, "maximumValue", 100);
            control->props.slider.value = 
                get_nib_int(ctrl_start, ctrl_end, "initialValue", 50);
            break;
            
        default:
            break;
    }
    
    return true;
}

/**
 * Parse a NIB menu item.
 */
static bool parse_nib_menu_item(const char *item_start, const char *item_end,
                                MenuItem *item) {
    /* Get title first */
    char title[MAX_TITLE_LENGTH];
    bool has_title = get_nib_string(item_start, item_end, "title", title, sizeof(title));
    
    /* Check for separator */
    if (!has_title || title[0] == '\0' || strcmp(title, "-") == 0) {
        char cmd[32];
        if (!get_nib_string(item_start, item_end, "command", cmd, sizeof(cmd))) {
            item->is_separator = true;
            item->title[0] = '\0';
            item->key_equivalent[0] = '\0';
            item->submenu = NULL;
            return true;
        }
    }
    
    item->is_separator = false;
    strncpy(item->title, title, sizeof(item->title) - 1);
    item->title[sizeof(item->title) - 1] = '\0';
    
    /* Get key equivalent */
    get_nib_string(item_start, item_end, "keyEquivalent", 
                   item->key_equivalent, sizeof(item->key_equivalent));
    
    /* Check for submenu */
    item->submenu = NULL;
    const char *submenu_start = strstr(item_start, "name=\"submenu\"");
    if (submenu_start != NULL && submenu_start < item_end) {
        while (submenu_start > item_start && *submenu_start != '<') {
            submenu_start--;
        }
        
        const char *submenu_end = find_element_end(submenu_start, 
                                                   (size_t)(item_end - submenu_start));
        if (submenu_end != NULL) {
            item->submenu = malloc(sizeof(Menu));
            if (item->submenu != NULL) {
                memset(item->submenu, 0, sizeof(Menu));
                
                get_nib_string(submenu_start, submenu_end, "title",
                              item->submenu->title, sizeof(item->submenu->title));
                
                const char *items_start = strstr(submenu_start, "name=\"items\"");
                if (items_start != NULL && items_start < submenu_end) {
                    const char *search = items_start;
                    while (item->submenu->item_count < MAX_MENU_ITEMS) {
                        const char *mi_start = strstr(search, "class=\"IBCarbonMenuItem\"");
                        if (mi_start == NULL || mi_start >= submenu_end) {
                            break;
                        }
                        
                        while (mi_start > search && *mi_start != '<') {
                            mi_start--;
                        }
                        
                        const char *mi_end = find_element_end(mi_start,
                                                              (size_t)(submenu_end - mi_start));
                        if (mi_end == NULL) {
                            break;
                        }
                        
                        if (parse_nib_menu_item(mi_start, mi_end,
                                &item->submenu->items[item->submenu->item_count])) {
                            item->submenu->item_count++;
                        }
                        
                        search = mi_end;
                    }
                }
            }
        }
    }
    
    return true;
}

/**
 * Parse a NIB menu.
 */
static bool parse_nib_menu(const char *menu_start, const char *menu_end,
                           Menu *menu) {
    get_nib_string(menu_start, menu_end, "title", menu->title, sizeof(menu->title));
    
    int menu_id = get_nib_int(menu_start, menu_end, "menuID", 0);
    if (menu_id == 0) {
        strcpy(menu->name, "_NSMainMenu");
    } else {
        menu->name[0] = '\0';
    }
    
    menu->item_count = 0;
    
    const char *items_start = strstr(menu_start, "name=\"items\"");
    if (items_start != NULL && items_start < menu_end) {
        const char *search = items_start;
        
        while (menu->item_count < MAX_MENU_ITEMS) {
            const char *item_start = strstr(search, "class=\"IBCarbonMenuItem\"");
            if (item_start == NULL || item_start >= menu_end) {
                break;
            }
            
            while (item_start > search && *item_start != '<') {
                item_start--;
            }
            
            const char *item_end = find_element_end(item_start,
                                                    (size_t)(menu_end - item_start));
            if (item_end == NULL) {
                break;
            }
            
            if (parse_nib_menu_item(item_start, item_end,
                    &menu->items[menu->item_count])) {
                menu->item_count++;
            }
            
            search = item_end;
        }
    }
    
    return true;
}

/**
 * Parse a NIB window.
 */
static bool parse_nib_window(const char *win_start, const char *win_end,
                             Window *window) {
    get_nib_string(win_start, win_end, "title", window->title, sizeof(window->title));
    
    char rect_str[64];
    if (get_nib_string(win_start, win_end, "windowRect", rect_str, sizeof(rect_str))) {
        parse_nib_window_rect(rect_str, &window->frame);
    }
    
    window->has_close_box = !get_nib_bool(win_start, win_end, "hasNoCloseBox", false);
    window->has_collapse_box = !get_nib_bool(win_start, win_end, "hasNoCollapseBox", false);
    window->resizable = get_nib_bool(win_start, win_end, "isResizable", false);
    
    window->control_count = 0;
    window->content_size.width = window->frame.width;
    window->content_size.height = window->frame.height;
    
    const char *root_ctrl = strstr(win_start, "name=\"rootControl\"");
    if (root_ctrl != NULL && root_ctrl < win_end) {
        while (root_ctrl > win_start && *root_ctrl != '<') {
            root_ctrl--;
        }
        
        const char *rc_end = find_element_end(root_ctrl, (size_t)(win_end - root_ctrl));
        if (rc_end != NULL) {
            char bounds_str[64];
            if (get_nib_string(root_ctrl, rc_end, "bounds", bounds_str, sizeof(bounds_str))) {
                Rect bounds;
                if (parse_nib_bounds(bounds_str, &bounds)) {
                    window->content_size.width = bounds.width;
                    window->content_size.height = bounds.height;
                }
            }
            
            const char *subviews = strstr(root_ctrl, "name=\"subviews\"");
            if (subviews != NULL && subviews < rc_end) {
                static const char *nib_control_classes[] = {
                    "IBCarbonButton", "IBCarbonCheckBox", "IBCarbonStaticText",
                    "IBCarbonEditText", "IBCarbonSlider", "IBCarbonSeparator",
                    "IBCarbonPopupButton", NULL
                };
                
                const char *search = subviews;
                
                while (window->control_count < MAX_CONTROLS && search < rc_end) {
                    const char *nearest = NULL;
                    const char *nearest_class = NULL;
                    
                    for (int i = 0; nib_control_classes[i] != NULL; i++) {
                        char pattern[64];
                        snprintf(pattern, sizeof(pattern), "class=\"%s\"", 
                                nib_control_classes[i]);
                        
                        const char *found = strstr(search, pattern);
                        if (found != NULL && found < rc_end) {
                            if (nearest == NULL || found < nearest) {
                                nearest = found;
                                nearest_class = nib_control_classes[i];
                            }
                        }
                    }
                    
                    if (nearest == NULL) {
                        break;
                    }
                    
                    const char *ctrl_start = nearest;
                    while (ctrl_start > search && *ctrl_start != '<') {
                        ctrl_start--;
                    }
                    
                    const char *ctrl_end = find_element_end(ctrl_start,
                                                           (size_t)(rc_end - ctrl_start));
                    if (ctrl_end == NULL) {
                        break;
                    }
                    
                    if (parse_nib_control(ctrl_start, ctrl_end,
                            &window->controls[window->control_count], nearest_class)) {
                        window->control_count++;
                    }
                    
                    search = ctrl_end;
                }
            }
        }
    }
    
    return true;
}

/**
 * Parse a Carbon NIB objects.xib file.
 */
bool parse_carbon_nib(const char *input, size_t length, Document *doc) {
    if (input == NULL || doc == NULL) {
        return false;
    }
    
    doc->window_count = 0;
    doc->menu_count = 0;
    
    if (strstr(input, "IBCarbonFramework") == NULL &&
        strstr(input, "IBCarbonWindow") == NULL) {
        fprintf(stderr, "Error: Input file is not a Carbon NIB file\n");
        return false;
    }
    
    const char *all_objects = strstr(input, "name=\"allObjects\"");
    if (all_objects == NULL) {
        all_objects = input;
    }
    
    const char *search_end = input + length;
    
    /* Parse windows */
    const char *search = all_objects;
    while (doc->window_count < MAX_WINDOWS) {
        const char *found = strstr(search, "class=\"IBCarbonWindow\"");
        if (found == NULL || found >= search_end) {
            break;
        }
        
        const char *win_start = found;
        while (win_start > search && *win_start != '<') {
            win_start--;
        }
        
        const char *win_end = find_element_end(win_start, 
                                               (size_t)(search_end - win_start));
        if (win_end == NULL) {
            break;
        }
        
        if (parse_nib_window(win_start, win_end, 
                            &doc->windows[doc->window_count])) {
            doc->window_count++;
        }
        
        search = win_end;
    }
    
    /* Parse main menu bar */
    search = all_objects;
    while (doc->menu_count < MAX_MENUS) {
        const char *found = strstr(search, "class=\"IBCarbonMenu\"");
        if (found == NULL || found >= search_end) {
            break;
        }
        
        const char *menu_start = found;
        while (menu_start > search && *menu_start != '<') {
            menu_start--;
        }
        
        /* Skip popup menus */
        const char *name_attr = strstr(menu_start, "name=\"");
        if (name_attr != NULL && name_attr < found) {
            const char *name_end = strchr(name_attr + 6, '"');
            if (name_end != NULL) {
                size_t name_len = (size_t)(name_end - (name_attr + 6));
                if (name_len == 4 && strncmp(name_attr + 6, "menu", 4) == 0) {
                    search = found + 1;
                    continue;
                }
            }
        }
        
        const char *menu_end = find_element_end(menu_start,
                                                (size_t)(search_end - menu_start));
        if (menu_end == NULL) {
            break;
        }
        
        if (parse_nib_menu(menu_start, menu_end,
                          &doc->menus[doc->menu_count])) {
            doc->menu_count++;
        }
        
        search = menu_end;
    }
    
    return true;
}
