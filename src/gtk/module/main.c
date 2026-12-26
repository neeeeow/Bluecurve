/*
  Bluecurve GTK 3 module
  Copyright (C) 2027 neeeeow (https://github.com/neeeeow/Bluecurve)

  This program is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

#include <gtk/gtk.h>

#include "window_tweaks.h"
#include "image_tweaks.h"
#include "button_tweaks.h"
#include "menu_item_tweaks.h"
#include "scrolled_window_tweaks.h"
#include "tree_view_tweaks.h"
#include "statusbar_tweaks.h"
#include "message_dialog_tweaks.h"

// Hash table for mapping normalized stock labels to icon names
static GHashTable *label_icon_map = NULL;
// Are we disabling CSDs?
gboolean no_csd = FALSE;

static gboolean
normalize_label(const gchar *label, gchar *buf, const gsize buf_size)
{
	if (!label)
		return FALSE;

	while (*label == ' ')
		label++;
	if (!*label)
		return FALSE;

	gsize len = 0;
	for (const gchar *p = label; *p; p++) {
		if (*p == '_') {
			if (p[1] == '_')
				p++; // Escaped "__" -> literal '_'
			else
				continue; // Skip mnemonic marker
		}

		if (len + 1 >= buf_size)
			return FALSE;
		buf[len++] = *p;
	}
	buf[len] = '\0';

	// Strip trailing spaces and ellipses ("..." or UTF-8 "…")
	while (len > 0) {
		if (buf[len - 1] == ' ')
			len--;
		else if (g_str_has_suffix(buf, "...") || g_str_has_suffix(buf, "…"))
			len -= 3;
		else
			break;
		buf[len] = '\0';
	}

	return len > 0;
}

static void
insert_label_icon(const gchar *label, gchar *icon_name)
{
	gchar buf[128];
	if (normalize_label(label, buf, sizeof(buf)) && !g_hash_table_contains(label_icon_map, buf))
		g_hash_table_insert(label_icon_map, g_strdup(buf), icon_name);
}

static void
init_label_icon_map(void)
{
	static const struct {
		const gchar *label;
		gchar *icon;
	} stock_label_icons[] = {
		{ "_About", "help-about" },
		{ "_Add", "list-add" },
		{ "_Apply", "gtk-apply" },
		{ "_Bold", "format-text-bold" },
		{ "_Cancel", "gtk-cancel" },
		{ "_CD-ROM", "media-optical" },
		{ "_Clear", "edit-clear" },
		{ "_Close", "window-close" },
		{ "_Convert", "gtk-convert" },
		{ "C_onnect", "gtk-connect" },
		{ "_Copy", "edit-copy" },
		{ "C_redits", "help-about" },
		{ "Cu_t", "edit-cut" },
		{ "_Delete", "edit-delete" },
		{ "_Discard", "gtk-discard" },
		{ "_Disconnect", "gtk-disconnect" },
		{ "_Execute", "system-run" },
		{ "_Edit", "gtk-edit" },
		{ "_File", "text-x-generic" },
		{ "_Find", "edit-find" },
		{ "Find and _Replace", "edit-find-replace" },
		{ "_Floppy", "media-floppy" },
		{ "_Fullscreen", "view-fullscreen" },
		{ "_Leave Fullscreen", "view-restore" },
		{ "_Bottom", "go-bottom" },
		{ "_First", "go-first" },
		{ "_Last", "go-last" },
		{ "_Top", "go-top" },
		{ "_Back", "go-previous" },
		{ "_Down", "go-down" },
		{ "_Forward", "go-next" },
		{ "_Up", "go-up" },
		{ "_Hard Disk", "drive-harddisk" },
		{ "_Help", "help-contents" },
		{ "_Home", "go-home" },
		{ "Increase Indent", "format-indent-more" },
		{ "Decrease Indent", "format-indent-less" },
		{ "_Index", "gtk-index" },
		{ "_Information", "dialog-information" },
		{ "_Italic", "format-text-italic" },
		{ "_Jump to", "go-jump" },
		{ "_Network", "network-idle" },
		{ "_New", "document-new" },
		{ "_No", "gtk-no" },
		{ "_OK", "gtk-ok" },
		{ "_Open", "document-open" },
		{ "Landscape", "gtk-orientation-landscape" },
		{ "Portrait", "gtk-orientation-portrait" },
		{ "Reverse landscape", "gtk-orientation-reverse-landscape" },
		{ "Reverse portrait", "gtk-orientation-reverse-portrait" },
		{ "Page Set_up", "gtk-page-setup" },
		{ "_Paste", "edit-paste" },
		{ "_Preferences", "gtk-preferences" },
		{ "_Print", "document-print" },
		{ "Print Pre_view", "document-print-preview" },
		{ "_Properties", "document-properties" },
		{ "_Quit", "application-exit" },
		{ "_Redo", "edit-redo" },
		{ "_Refresh", "view-refresh" },
		{ "_Remove", "list-remove" },
		{ "_Revert", "document-revert" },
		{ "_Save", "document-save" },
		{ "Save _As", "document-save-as" },
		{ "Select _All", "edit-select-all" },
		{ "_Color", "gtk-select-color" },
		{ "_Font", "gtk-select-font" },
		{ "_Ascending", "view-sort-ascending" },
		{ "_Descending", "view-sort-descending" },
		{ "_Spell Check", "tools-check-spelling" },
		{ "_Stop", "process-stop" },
		{ "_Strikethrough", "format-text-strikethrough" },
		{ "_Undelete", "gtk-undelete" },
		{ "_Underline", "format-text-underline" },
		{ "_Undo", "edit-undo" },
		{ "_Yes", "gtk-yes" },
		{ "_Normal Size", "zoom-original" },
		{ "Best _Fit", "zoom-fit-best" },
		{ "Zoom _In", "zoom-in" },
		{ "Zoom _Out", "zoom-out" },
	};

	label_icon_map = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
	for (gsize i = 0; i < G_N_ELEMENTS(stock_label_icons); i++) {
		const gchar *raw = stock_label_icons[i].label;
		gchar *icon = stock_label_icons[i].icon;

		// Register both English and localized GTK 3 stock labels
		insert_label_icon(raw, icon);
		insert_label_icon(g_dpgettext2("gtk30", "Stock label", raw), icon);
		insert_label_icon(g_dpgettext2("gtk30", "Stock label, navigation", raw), icon);
		insert_label_icon(g_dgettext("gtk30", raw), icon);
	}
}

const gchar *
lookup_label_icon(const gchar *label)
{
	if (!label_icon_map || !label)
		return NULL;

	gchar buf[128];
	if (!normalize_label(label, buf, sizeof(buf)))
		return NULL;

	const gchar *icon_name = g_hash_table_lookup(label_icon_map, buf);
	GtkIconTheme *icon_theme = icon_name ? gtk_icon_theme_get_default() : NULL;
	return (icon_theme && gtk_icon_theme_has_icon(icon_theme, icon_name)) ? icon_name : NULL;
}

static gboolean
is_bluecurve_theme(GtkSettings *settings)
{
	const gchar *theme_env = g_getenv("GTK_THEME");
	if (theme_env && *theme_env)
		return g_str_has_prefix(theme_env, "Bluecurve");

	if (!settings)
		return FALSE;

	gchar *theme_name = NULL;
	g_object_get(settings, "gtk-theme-name", &theme_name, NULL);
	const gboolean match = theme_name && g_str_has_prefix(theme_name, "Bluecurve");
	g_free(theme_name);
	return match;
}

G_MODULE_EXPORT void
gtk_module_init(gint *argc, gchar ***argv)
{
	(void)argc;
	(void)argv;

	// Only activate the module when a Bluecurve theme is in use
	GtkSettings *settings = gtk_settings_get_default();
	if (!is_bluecurve_theme(settings))
		return;

	static gboolean initialized = FALSE;
	if (initialized)
		return;
	initialized = TRUE;

	init_label_icon_map();
	no_csd = (g_strcmp0(g_getenv("GTK_CSD"), "0") == 0);

	if (settings) {
		// Apply some settings to make GTK 3 behave more like GTK 2
		g_object_set(
			settings,
			"gtk-primary-button-warps-slider", FALSE,
			"gtk-overlay-scrolling", FALSE,
			"gtk-button-images", TRUE,
			"gtk-menu-images", TRUE,
			NULL
		);
		if (no_csd)
			g_object_set(settings, "gtk-dialogs-use-header", FALSE, NULL);
	}

	override_window_class();
	override_image_class();
	override_button_class();
	override_menu_item_class();
	override_scrolled_window_class();
	override_tree_view_class();
	override_statusbar_class();
	override_message_dialog_class();
}

G_MODULE_EXPORT const gchar *
g_module_check_init(GModule *module)
{
	// Ensures that the module is never unloaded
	g_module_make_resident(module);
	return NULL;
}
