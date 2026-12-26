#pragma once

#include <glib.h>

extern gboolean no_csd;
const gchar *lookup_label_icon(const gchar *label);

void override_window_class(void);
void override_image_class(void);
void override_button_class(void);
void override_menu_item_class(void);
void override_scrolled_window_class(void);
void override_tree_view_class(void);
void override_statusbar_class(void);
void override_message_dialog_class(void);
