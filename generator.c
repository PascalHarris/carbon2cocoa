/*
 * generator.c
 * 
 * Cocoa XIB XML generator.
 * 
 * This module generates modern Cocoa XIB XML from the parsed Document
 * structure. The output can be opened and edited in current versions
 * of Xcode.
 * 
 * Mapping from Carbon to Cocoa:
 *   IBHIWindowTemplate -> NSWindow
 *   IBHIRootControl    -> NSView (content view)
 *   IBHIButton         -> NSButton (push style)
 *   IBHICheckBox       -> NSButton (checkbox style)
 *   IBHIStaticText     -> NSTextField (label)
 *   IBHIEditText       -> NSTextField (editable)
 *   IBHISlider         -> NSSlider
 *   IBHISeparator      -> NSBox (separator)
 *   IBHIPopUpMenu      -> NSPopUpButton
 *   IBHIMenu           -> NSMenu
 *   IBHIMenuItem       -> NSMenuItem
 * 
 * Copyright (c) 2025 Pascal Harris, 45RPM Software
 * Licensed under the MIT License
 */

#include "carbon2cocoa.h"

/*
 * =============================================================================
 * Helper Functions
 * =============================================================================
 */

/**
 * Append indentation to output buffer.
 */
static bool append_indent(StringBuffer *output, int indent) {
    for (int i = 0; i < indent; i++) {
        if (!strbuf_append(output, " ")) {
            return false;
        }
    }
    return true;
}

/**
 * Get escaped version of a string for use in XML attributes.
 */
static void get_escaped_attr(const char *input, char *output, size_t output_size) {
    xml_escape(input, output, output_size);
}

/*
 * =============================================================================
 * Menu Generation
 * =============================================================================
 */

/**
 * Generate XML for a menu item.
 */
static bool generate_menu_item_xml(const MenuItem *item, StringBuffer *output,
                                   int indent, uint32_t *id_counter) {
    char escaped_title[MAX_TITLE_LENGTH * 2];
    char escaped_key[16];
    
    (*id_counter)++;
    uint32_t item_id = *id_counter;
    
    if (item->is_separator) {
        /* Separator item */
        if (!append_indent(output, indent)) { return false; }
        if (!strbuf_appendf(output, "<menuItem isSeparatorItem=\"YES\" id=\"%u\"/>\n",
                            item_id)) { return false; }
    } else if (item->submenu != NULL) {
        /* Item with submenu */
        get_escaped_attr(item->title, escaped_title, sizeof(escaped_title));
        
        if (!append_indent(output, indent)) { return false; }
        if (!strbuf_appendf(output, "<menuItem title=\"%s\" id=\"%u\">\n",
                            escaped_title, item_id)) { return false; }
        
        /* Generate submenu */
        if (!generate_menu_xml(item->submenu, output, indent + 4, id_counter)) {
            return false;
        }
        
        if (!append_indent(output, indent)) { return false; }
        if (!strbuf_append(output, "</menuItem>\n")) { return false; }
    } else {
        /* Regular menu item */
        get_escaped_attr(item->title, escaped_title, sizeof(escaped_title));
        get_escaped_attr(item->key_equivalent, escaped_key, sizeof(escaped_key));
        
        if (!append_indent(output, indent)) { return false; }
        
        if (escaped_key[0] != '\0') {
            if (!strbuf_appendf(output, 
                    "<menuItem title=\"%s\" keyEquivalent=\"%s\" id=\"%u\"/>\n",
                    escaped_title, escaped_key, item_id)) { return false; }
        } else {
            if (!strbuf_appendf(output, "<menuItem title=\"%s\" id=\"%u\"/>\n",
                    escaped_title, item_id)) { return false; }
        }
    }
    
    return true;
}

/**
 * Generate XML for a menu.
 */
bool generate_menu_xml(const Menu *menu, StringBuffer *output, 
                       int indent, uint32_t *id_counter) {
    char escaped_title[MAX_TITLE_LENGTH * 2];
    get_escaped_attr(menu->title, escaped_title, sizeof(escaped_title));
    
    (*id_counter)++;
    uint32_t menu_id = *id_counter;
    
    /* Check if this is the main menu */
    bool is_main = (strcmp(menu->name, "_NSMainMenu") == 0);
    
    if (!append_indent(output, indent)) { return false; }
    
    if (is_main) {
        if (!strbuf_appendf(output, 
                "<menu title=\"%s\" systemMenu=\"main\" id=\"%u\">\n",
                escaped_title, menu_id)) { return false; }
    } else {
        if (!strbuf_appendf(output, "<menu title=\"%s\" id=\"%u\">\n",
                escaped_title, menu_id)) { return false; }
    }
    
    /* Generate items */
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_append(output, "<items>\n")) { return false; }
    
    for (int i = 0; i < menu->item_count; i++) {
        if (!generate_menu_item_xml(&menu->items[i], output, 
                                    indent + 8, id_counter)) {
            return false;
        }
    }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_append(output, "</items>\n")) { return false; }
    
    if (!append_indent(output, indent)) { return false; }
    if (!strbuf_append(output, "</menu>\n")) { return false; }
    
    return true;
}

/*
 * =============================================================================
 * Control Generation
 * =============================================================================
 */

/**
 * Generate XML for a button control.
 */
static bool generate_button_xml(const Control *control, StringBuffer *output,
                                int indent, uint32_t *id_counter) {
    char escaped_title[MAX_TITLE_LENGTH * 2];
    get_escaped_attr(control->title, escaped_title, sizeof(escaped_title));
    
    (*id_counter)++;
    uint32_t button_id = *id_counter;
    (*id_counter)++;
    uint32_t cell_id = *id_counter;
    
    if (!append_indent(output, indent)) { return false; }
    if (!strbuf_appendf(output,
            "<button verticalHuggingPriority=\"750\" fixedFrame=\"YES\" "
            "translatesAutoresizingMaskIntoConstraints=\"NO\" id=\"%u\">\n",
            button_id)) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_appendf(output,
            "<rect key=\"frame\" x=\"%d\" y=\"%d\" width=\"%d\" height=\"%d\"/>\n",
            control->frame.x, control->frame.y,
            control->frame.width, control->frame.height)) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_append(output,
            "<autoresizingMask key=\"autoresizingMask\" "
            "flexibleMaxX=\"YES\" flexibleMinY=\"YES\"/>\n")) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_appendf(output,
            "<buttonCell key=\"cell\" type=\"push\" title=\"%s\" "
            "bezelStyle=\"rounded\" alignment=\"center\" borderStyle=\"border\" "
            "imageScaling=\"proportionallyDown\" inset=\"2\" id=\"%u\">\n",
            escaped_title, cell_id)) { return false; }
    
    if (!append_indent(output, indent + 8)) { return false; }
    if (!strbuf_append(output,
            "<behavior key=\"behavior\" pushIn=\"YES\" "
            "lightByBackground=\"YES\" lightByGray=\"YES\"/>\n")) { return false; }
    
    if (!append_indent(output, indent + 8)) { return false; }
    if (!strbuf_append(output, "<font key=\"font\" metaFont=\"system\"/>\n")) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_append(output, "</buttonCell>\n")) { return false; }
    
    if (!append_indent(output, indent)) { return false; }
    if (!strbuf_append(output, "</button>\n")) { return false; }
    
    return true;
}

/**
 * Generate XML for a checkbox control.
 */
static bool generate_checkbox_xml(const Control *control, StringBuffer *output,
                                  int indent, uint32_t *id_counter) {
    char escaped_title[MAX_TITLE_LENGTH * 2];
    get_escaped_attr(control->title, escaped_title, sizeof(escaped_title));
    
    (*id_counter)++;
    uint32_t button_id = *id_counter;
    (*id_counter)++;
    uint32_t cell_id = *id_counter;
    
    const char *state = control->props.checkbox.state ? "on" : "off";
    
    if (!append_indent(output, indent)) { return false; }
    if (!strbuf_appendf(output,
            "<button verticalHuggingPriority=\"750\" fixedFrame=\"YES\" "
            "translatesAutoresizingMaskIntoConstraints=\"NO\" id=\"%u\">\n",
            button_id)) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_appendf(output,
            "<rect key=\"frame\" x=\"%d\" y=\"%d\" width=\"%d\" height=\"%d\"/>\n",
            control->frame.x, control->frame.y,
            control->frame.width, control->frame.height)) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_append(output,
            "<autoresizingMask key=\"autoresizingMask\" "
            "flexibleMaxX=\"YES\" flexibleMinY=\"YES\"/>\n")) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_appendf(output,
            "<buttonCell key=\"cell\" type=\"check\" title=\"%s\" "
            "bezelStyle=\"regularSquare\" imagePosition=\"left\" state=\"%s\" "
            "inset=\"2\" id=\"%u\">\n",
            escaped_title, state, cell_id)) { return false; }
    
    if (!append_indent(output, indent + 8)) { return false; }
    if (!strbuf_append(output,
            "<behavior key=\"behavior\" changeContents=\"YES\" "
            "doesNotDimImage=\"YES\" lightByContents=\"YES\"/>\n")) { return false; }
    
    if (!append_indent(output, indent + 8)) { return false; }
    if (!strbuf_append(output, "<font key=\"font\" metaFont=\"system\"/>\n")) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_append(output, "</buttonCell>\n")) { return false; }
    
    if (!append_indent(output, indent)) { return false; }
    if (!strbuf_append(output, "</button>\n")) { return false; }
    
    return true;
}

/**
 * Generate XML for a label (static text).
 */
static bool generate_label_xml(const Control *control, StringBuffer *output,
                               int indent, uint32_t *id_counter) {
    char escaped_title[MAX_TITLE_LENGTH * 2];
    get_escaped_attr(control->title, escaped_title, sizeof(escaped_title));
    
    (*id_counter)++;
    uint32_t field_id = *id_counter;
    (*id_counter)++;
    uint32_t cell_id = *id_counter;
    
    if (!append_indent(output, indent)) { return false; }
    if (!strbuf_appendf(output,
            "<textField horizontalHuggingPriority=\"251\" "
            "verticalHuggingPriority=\"750\" fixedFrame=\"YES\" "
            "translatesAutoresizingMaskIntoConstraints=\"NO\" id=\"%u\">\n",
            field_id)) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_appendf(output,
            "<rect key=\"frame\" x=\"%d\" y=\"%d\" width=\"%d\" height=\"%d\"/>\n",
            control->frame.x, control->frame.y,
            control->frame.width, control->frame.height)) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_append(output,
            "<autoresizingMask key=\"autoresizingMask\" "
            "flexibleMaxX=\"YES\" flexibleMinY=\"YES\"/>\n")) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_appendf(output,
            "<textFieldCell key=\"cell\" scrollable=\"YES\" "
            "lineBreakMode=\"clipping\" sendsActionOnEndEditing=\"YES\" "
            "title=\"%s\" id=\"%u\">\n",
            escaped_title, cell_id)) { return false; }
    
    if (!append_indent(output, indent + 8)) { return false; }
    if (!strbuf_append(output, "<font key=\"font\" metaFont=\"system\"/>\n")) { return false; }
    
    if (!append_indent(output, indent + 8)) { return false; }
    if (!strbuf_append(output,
            "<color key=\"textColor\" name=\"labelColor\" "
            "catalog=\"System\" colorSpace=\"catalog\"/>\n")) { return false; }
    
    if (!append_indent(output, indent + 8)) { return false; }
    if (!strbuf_append(output,
            "<color key=\"backgroundColor\" name=\"controlColor\" "
            "catalog=\"System\" colorSpace=\"catalog\"/>\n")) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_append(output, "</textFieldCell>\n")) { return false; }
    
    if (!append_indent(output, indent)) { return false; }
    if (!strbuf_append(output, "</textField>\n")) { return false; }
    
    return true;
}

/**
 * Generate XML for an editable text field.
 */
static bool generate_textfield_xml(const Control *control, StringBuffer *output,
                                   int indent, uint32_t *id_counter) {
    char escaped_title[MAX_TITLE_LENGTH * 2];
    get_escaped_attr(control->title, escaped_title, sizeof(escaped_title));
    
    (*id_counter)++;
    uint32_t field_id = *id_counter;
    (*id_counter)++;
    uint32_t cell_id = *id_counter;
    
    if (!append_indent(output, indent)) { return false; }
    if (!strbuf_appendf(output,
            "<textField verticalHuggingPriority=\"750\" fixedFrame=\"YES\" "
            "translatesAutoresizingMaskIntoConstraints=\"NO\" id=\"%u\">\n",
            field_id)) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_appendf(output,
            "<rect key=\"frame\" x=\"%d\" y=\"%d\" width=\"%d\" height=\"%d\"/>\n",
            control->frame.x, control->frame.y,
            control->frame.width, control->frame.height)) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_append(output,
            "<autoresizingMask key=\"autoresizingMask\" "
            "flexibleMaxX=\"YES\" flexibleMinY=\"YES\"/>\n")) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_appendf(output,
            "<textFieldCell key=\"cell\" scrollable=\"YES\" "
            "lineBreakMode=\"clipping\" selectable=\"YES\" editable=\"YES\" "
            "sendsActionOnEndEditing=\"YES\" state=\"on\" borderStyle=\"bezel\" "
            "title=\"%s\" drawsBackground=\"YES\" id=\"%u\">\n",
            escaped_title, cell_id)) { return false; }
    
    if (!append_indent(output, indent + 8)) { return false; }
    if (!strbuf_append(output, "<font key=\"font\" metaFont=\"system\"/>\n")) { return false; }
    
    if (!append_indent(output, indent + 8)) { return false; }
    if (!strbuf_append(output,
            "<color key=\"textColor\" name=\"textColor\" "
            "catalog=\"System\" colorSpace=\"catalog\"/>\n")) { return false; }
    
    if (!append_indent(output, indent + 8)) { return false; }
    if (!strbuf_append(output,
            "<color key=\"backgroundColor\" name=\"textBackgroundColor\" "
            "catalog=\"System\" colorSpace=\"catalog\"/>\n")) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_append(output, "</textFieldCell>\n")) { return false; }
    
    if (!append_indent(output, indent)) { return false; }
    if (!strbuf_append(output, "</textField>\n")) { return false; }
    
    return true;
}

/**
 * Generate XML for a slider control.
 */
static bool generate_slider_xml(const Control *control, StringBuffer *output,
                                int indent, uint32_t *id_counter) {
    (*id_counter)++;
    uint32_t slider_id = *id_counter;
    (*id_counter)++;
    uint32_t cell_id = *id_counter;
    
    if (!append_indent(output, indent)) { return false; }
    if (!strbuf_appendf(output,
            "<slider verticalHuggingPriority=\"750\" fixedFrame=\"YES\" "
            "translatesAutoresizingMaskIntoConstraints=\"NO\" id=\"%u\">\n",
            slider_id)) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_appendf(output,
            "<rect key=\"frame\" x=\"%d\" y=\"%d\" width=\"%d\" height=\"%d\"/>\n",
            control->frame.x, control->frame.y,
            control->frame.width, control->frame.height)) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_append(output,
            "<autoresizingMask key=\"autoresizingMask\" "
            "flexibleMaxX=\"YES\" flexibleMinY=\"YES\"/>\n")) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_appendf(output,
            "<sliderCell key=\"cell\" continuous=\"YES\" state=\"on\" "
            "alignment=\"left\" minValue=\"%d\" maxValue=\"%d\" "
            "doubleValue=\"%d\" tickMarkPosition=\"above\" "
            "sliderType=\"linear\" id=\"%u\"/>\n",
            control->props.slider.min_value,
            control->props.slider.max_value,
            control->props.slider.value,
            cell_id)) { return false; }
    
    if (!append_indent(output, indent)) { return false; }
    if (!strbuf_append(output, "</slider>\n")) { return false; }
    
    return true;
}

/**
 * Generate XML for a separator control.
 */
static bool generate_separator_xml(const Control *control, StringBuffer *output,
                                   int indent, uint32_t *id_counter) {
    (*id_counter)++;
    uint32_t box_id = *id_counter;
    
    if (!append_indent(output, indent)) { return false; }
    if (!strbuf_appendf(output,
            "<box horizontalHuggingPriority=\"750\" boxType=\"separator\" "
            "fixedFrame=\"YES\" translatesAutoresizingMaskIntoConstraints=\"NO\" "
            "id=\"%u\">\n", box_id)) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_appendf(output,
            "<rect key=\"frame\" x=\"%d\" y=\"%d\" width=\"%d\" height=\"5\"/>\n",
            control->frame.x, control->frame.y,
            control->frame.width)) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_append(output,
            "<autoresizingMask key=\"autoresizingMask\" "
            "flexibleMaxX=\"YES\" flexibleMinY=\"YES\"/>\n")) { return false; }
    
    if (!append_indent(output, indent)) { return false; }
    if (!strbuf_append(output, "</box>\n")) { return false; }
    
    return true;
}

/**
 * Generate XML for a popup button control.
 */
static bool generate_popup_xml(const Control *control, StringBuffer *output,
                               int indent, uint32_t *id_counter) {
    char escaped_title[MAX_TITLE_LENGTH * 2];
    get_escaped_attr(control->title, escaped_title, sizeof(escaped_title));
    
    (*id_counter)++;
    uint32_t popup_id = *id_counter;
    (*id_counter)++;
    uint32_t cell_id = *id_counter;
    (*id_counter)++;
    uint32_t menu_id = *id_counter;
    
    if (!append_indent(output, indent)) { return false; }
    if (!strbuf_appendf(output,
            "<popUpButton verticalHuggingPriority=\"750\" fixedFrame=\"YES\" "
            "translatesAutoresizingMaskIntoConstraints=\"NO\" id=\"%u\">\n",
            popup_id)) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_appendf(output,
            "<rect key=\"frame\" x=\"%d\" y=\"%d\" width=\"%d\" height=\"%d\"/>\n",
            control->frame.x, control->frame.y,
            control->frame.width, control->frame.height)) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_append(output,
            "<autoresizingMask key=\"autoresizingMask\" "
            "flexibleMaxX=\"YES\" flexibleMinY=\"YES\"/>\n")) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_appendf(output,
            "<popUpButtonCell key=\"cell\" type=\"push\" title=\"%s\" "
            "bezelStyle=\"rounded\" alignment=\"left\" "
            "lineBreakMode=\"truncatingTail\" state=\"on\" "
            "borderStyle=\"borderAndBezel\" imageScaling=\"proportionallyDown\" "
            "inset=\"2\" id=\"%u\">\n",
            escaped_title, cell_id)) { return false; }
    
    if (!append_indent(output, indent + 8)) { return false; }
    if (!strbuf_append(output,
            "<behavior key=\"behavior\" lightByBackground=\"YES\" "
            "lightByGray=\"YES\"/>\n")) { return false; }
    
    if (!append_indent(output, indent + 8)) { return false; }
    if (!strbuf_append(output, "<font key=\"font\" metaFont=\"system\"/>\n")) { return false; }
    
    if (!append_indent(output, indent + 8)) { return false; }
    if (!strbuf_appendf(output, "<menu key=\"menu\" id=\"%u\">\n", menu_id)) { return false; }
    
    if (!append_indent(output, indent + 12)) { return false; }
    if (!strbuf_append(output, "<items>\n")) { return false; }
    
    /* Generate popup items */
    for (int i = 0; i < control->props.popup.item_count; i++) {
        (*id_counter)++;
        char escaped_item[MAX_TITLE_LENGTH * 2];
        get_escaped_attr(control->props.popup.items[i].title, 
                        escaped_item, sizeof(escaped_item));
        
        if (!append_indent(output, indent + 16)) { return false; }
        if (!strbuf_appendf(output, 
                "<menuItem title=\"%s\" id=\"%u\"/>\n",
                escaped_item, *id_counter)) { return false; }
    }
    
    if (!append_indent(output, indent + 12)) { return false; }
    if (!strbuf_append(output, "</items>\n")) { return false; }
    
    if (!append_indent(output, indent + 8)) { return false; }
    if (!strbuf_append(output, "</menu>\n")) { return false; }
    
    if (!append_indent(output, indent + 4)) { return false; }
    if (!strbuf_append(output, "</popUpButtonCell>\n")) { return false; }
    
    if (!append_indent(output, indent)) { return false; }
    if (!strbuf_append(output, "</popUpButton>\n")) { return false; }
    
    return true;
}

/**
 * Generate XML for any control type.
 */
bool generate_control_xml(const Control *control, StringBuffer *output,
                          int indent, uint32_t *id_counter) {
    switch (control->type) {
        case CTRL_BUTTON:
            return generate_button_xml(control, output, indent, id_counter);
        case CTRL_CHECKBOX:
            return generate_checkbox_xml(control, output, indent, id_counter);
        case CTRL_LABEL:
            return generate_label_xml(control, output, indent, id_counter);
        case CTRL_TEXTFIELD:
            return generate_textfield_xml(control, output, indent, id_counter);
        case CTRL_SLIDER:
            return generate_slider_xml(control, output, indent, id_counter);
        case CTRL_SEPARATOR:
            return generate_separator_xml(control, output, indent, id_counter);
        case CTRL_POPUP:
            return generate_popup_xml(control, output, indent, id_counter);
        default:
            return true;  /* Skip unknown types */
    }
}

/*
 * =============================================================================
 * Window Generation
 * =============================================================================
 */

/**
 * Generate XML for a window.
 */
bool generate_window_xml(const Window *window, StringBuffer *output, 
                         uint32_t *id_counter) {
    char escaped_title[MAX_TITLE_LENGTH * 2];
    get_escaped_attr(window->title, escaped_title, sizeof(escaped_title));
    
    (*id_counter)++;
    uint32_t window_id = *id_counter;
    (*id_counter)++;
    uint32_t content_id = *id_counter;
    
    /* Window opening tag */
    if (!strbuf_appendf(output,
            "        <window title=\"%s\" "
            "allowsToolTipsWhenApplicationIsInactive=\"NO\" "
            "autorecalculatesKeyViewLoop=\"NO\" releasedWhenClosed=\"NO\" "
            "visibleAtLaunch=\"NO\" frameAutosaveName=\"\" id=\"%u\">\n",
            escaped_title, window_id)) { return false; }
    
    /* Window style mask */
    if (!strbuf_append(output, "            <windowStyleMask key=\"styleMask\"")) { return false; }
    if (!strbuf_append(output, " titled=\"YES\"")) { return false; }
    if (window->has_close_box) {
        if (!strbuf_append(output, " closable=\"YES\"")) { return false; }
    }
    if (window->has_collapse_box) {
        if (!strbuf_append(output, " miniaturizable=\"YES\"")) { return false; }
    }
    if (window->resizable) {
        if (!strbuf_append(output, " resizable=\"YES\"")) { return false; }
    }
    if (!strbuf_append(output, "/>\n")) { return false; }
    
    /* Content rect */
    if (!strbuf_appendf(output,
            "            <rect key=\"contentRect\" x=\"%d\" y=\"%d\" "
            "width=\"%d\" height=\"%d\"/>\n",
            window->frame.x, window->frame.y,
            window->content_size.width, window->content_size.height)) { return false; }
    
    /* Screen rect (placeholder) */
    if (!strbuf_append(output,
            "            <rect key=\"screenRect\" x=\"0.0\" y=\"0.0\" "
            "width=\"1920\" height=\"1080\"/>\n")) { return false; }
    
    /* Content view */
    if (!strbuf_appendf(output,
            "            <view key=\"contentView\" id=\"%u\">\n",
            content_id)) { return false; }
    
    if (!strbuf_appendf(output,
            "                <rect key=\"frame\" x=\"0.0\" y=\"0.0\" "
            "width=\"%d\" height=\"%d\"/>\n",
            window->content_size.width, window->content_size.height)) { return false; }
    
    if (!strbuf_append(output,
            "                <autoresizingMask key=\"autoresizingMask\"/>\n")) { return false; }
    
    /* Subviews (controls) */
    if (window->control_count > 0) {
        if (!strbuf_append(output, "                <subviews>\n")) { return false; }
        
        for (int i = 0; i < window->control_count; i++) {
            if (!generate_control_xml(&window->controls[i], output, 20, id_counter)) {
                return false;
            }
        }
        
        if (!strbuf_append(output, "                </subviews>\n")) { return false; }
    }
    
    if (!strbuf_append(output, "            </view>\n")) { return false; }
    if (!strbuf_append(output, "        </window>\n")) { return false; }
    
    return true;
}

/*
 * =============================================================================
 * Main Document Generation
 * =============================================================================
 */

/**
 * Generate complete Cocoa XIB XML from a parsed Document.
 */
bool generate_cocoa_xib(const Document *doc, StringBuffer *output) {
    uint32_t id_counter = 1000000000;
    
    /* XML header */
    if (!strbuf_append(output, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n")) { return false; }
    
    /* Document root */
    if (!strbuf_append(output,
            "<document type=\"com.apple.InterfaceBuilder3.Cocoa.XIB\" "
            "version=\"3.0\" toolsVersion=\"21701\" "
            "targetRuntime=\"MacOSX.Cocoa\" propertyAccessControl=\"none\" "
            "useAutolayout=\"YES\">\n")) { return false; }
    
    /* Dependencies */
    if (!strbuf_append(output, "    <dependencies>\n")) { return false; }
    if (!strbuf_append(output, "        <deployment identifier=\"macosx\"/>\n")) { return false; }
    if (!strbuf_append(output,
            "        <plugIn identifier=\"com.apple.InterfaceBuilder.CocoaPlugin\" "
            "version=\"21701\"/>\n")) { return false; }
    if (!strbuf_append(output, "    </dependencies>\n")) { return false; }
    
    /* Objects */
    if (!strbuf_append(output, "    <objects>\n")) { return false; }
    
    /* Standard custom objects */
    if (!strbuf_append(output,
            "        <customObject id=\"-2\" userLabel=\"File's Owner\" "
            "customClass=\"NSApplication\"/>\n")) { return false; }
    if (!strbuf_append(output,
            "        <customObject id=\"-1\" userLabel=\"First Responder\" "
            "customClass=\"FirstResponder\"/>\n")) { return false; }
    if (!strbuf_append(output,
            "        <customObject id=\"-3\" userLabel=\"Application\" "
            "customClass=\"NSObject\"/>\n")) { return false; }
    
    /* Generate menus */
    for (int i = 0; i < doc->menu_count; i++) {
        if (!generate_menu_xml(&doc->menus[i], output, 8, &id_counter)) {
            return false;
        }
    }
    
    /* Generate windows */
    for (int i = 0; i < doc->window_count; i++) {
        if (!generate_window_xml(&doc->windows[i], output, &id_counter)) {
            return false;
        }
    }
    
    if (!strbuf_append(output, "    </objects>\n")) { return false; }
    if (!strbuf_append(output, "</document>\n")) { return false; }
    
    return true;
}
