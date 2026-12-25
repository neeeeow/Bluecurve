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
#include "statusbar_tweaks.h"
#include "message_dialog_tweaks.h"

// Hash tables for mapping labels to icon names
GHashTable *label_icon_map = NULL;
// Are we disabling CSDs?
gboolean no_csd = FALSE;

G_MODULE_EXPORT void
gtk_module_init(gint *argc, gchar ***argv)
{
	(void)argc;
	(void)argv;

	// Only activate the module when a Bluecurve theme is in use
	GtkSettings *settings = gtk_settings_get_default();
	const gchar *theme_env = g_getenv("GTK_THEME");
	gchar *theme_setting = NULL;
	const gchar *theme_name = NULL;

	if (theme_env && *theme_env) {
		theme_name = theme_env;
	} else if (settings) {
		g_object_get(settings, "gtk-theme-name", &theme_setting, NULL);
		theme_name = theme_setting;
	}

	const gboolean is_bluecurve = theme_name && g_str_has_prefix(theme_name, "Bluecurve");
	g_free(theme_setting);
	if (!is_bluecurve)
		return;

	if (!label_icon_map) {
		// Initialize the table which converts stock labels to icon names
		label_icon_map = g_hash_table_new(g_str_hash, g_str_equal);
		g_hash_table_insert(label_icon_map, "_About", "help-about");
		g_hash_table_insert(label_icon_map, "_Add", "list-add");
		g_hash_table_insert(label_icon_map, "_Apply", "gtk-apply");
		g_hash_table_insert(label_icon_map, "_Bold", "format-text-bold");
		g_hash_table_insert(label_icon_map, "_Cancel", "gtk-cancel");
		g_hash_table_insert(label_icon_map, "_CD-ROM", "media-optical");
		g_hash_table_insert(label_icon_map, "_Clear", "edit-clear");
		g_hash_table_insert(label_icon_map, "_Close", "window-close");
		g_hash_table_insert(label_icon_map, "_Convert", "gtk-convert");
		g_hash_table_insert(label_icon_map, "C_onnect", "gtk-connect");
		g_hash_table_insert(label_icon_map, "_Copy", "edit-copy");
		g_hash_table_insert(label_icon_map, "C_redits", "help-about");
		g_hash_table_insert(label_icon_map, "Cu_t", "edit-cut");
		g_hash_table_insert(label_icon_map, "_Delete", "edit-delete");
		g_hash_table_insert(label_icon_map, "_Discard", "gtk-discard");
		g_hash_table_insert(label_icon_map, "_Disconnect", "gtk-disconnect");
		g_hash_table_insert(label_icon_map, "_Execute", "system-run");
		g_hash_table_insert(label_icon_map, "_Edit", "gtk-edit");
		g_hash_table_insert(label_icon_map, "_File", "text-x-generic");
		g_hash_table_insert(label_icon_map, "_Find", "edit-find");
		g_hash_table_insert(label_icon_map, "Find and _Replace", "edit-find-replace");
		g_hash_table_insert(label_icon_map, "_Floppy", "media-floppy");
		g_hash_table_insert(label_icon_map, "_Fullscreen", "view-fullscreen");
		g_hash_table_insert(label_icon_map, "_Leave Fullscreen", "view-restore");
		g_hash_table_insert(label_icon_map, "_Bottom", "go-bottom");
		g_hash_table_insert(label_icon_map, "_First", "go-first");
		g_hash_table_insert(label_icon_map, "_Last", "go-last");
		g_hash_table_insert(label_icon_map, "_Top", "go-top");
		g_hash_table_insert(label_icon_map, "_Back", "go-previous");
		g_hash_table_insert(label_icon_map, "_Down", "go-down");
		g_hash_table_insert(label_icon_map, "_Forward", "go-next");
		g_hash_table_insert(label_icon_map, "_Up", "go-up");
		g_hash_table_insert(label_icon_map, "_Hard Disk", "drive-harddisk");
		g_hash_table_insert(label_icon_map, "_Help", "help-contents");
		g_hash_table_insert(label_icon_map, "_Home", "go-home");
		g_hash_table_insert(label_icon_map, "Increase Indent", "format-indent-more");
		g_hash_table_insert(label_icon_map, "Decrease Indent", "format-indent-less");
		g_hash_table_insert(label_icon_map, "_Index", "gtk-index");
		g_hash_table_insert(label_icon_map, "_Information", "dialog-information");
		g_hash_table_insert(label_icon_map, "_Italic", "format-text-italic");
		g_hash_table_insert(label_icon_map, "_Jump to", "go-jump");
		g_hash_table_insert(label_icon_map, "_Network", "network-idle");
		g_hash_table_insert(label_icon_map, "_New", "document-new");
		g_hash_table_insert(label_icon_map, "_No", "gtk-no");
		g_hash_table_insert(label_icon_map, "_OK", "gtk-ok");
		g_hash_table_insert(label_icon_map, "_Open", "document-open");
		g_hash_table_insert(label_icon_map, "Landscape", "gtk-orientation-landscape");
		g_hash_table_insert(label_icon_map, "Portrait", "gtk-orientation-portrait");
		g_hash_table_insert(label_icon_map, "Reverse landscape", "gtk-orientation-reverse-landscape");
		g_hash_table_insert(label_icon_map, "Reverse portrait", "gtk-orientation-reverse-portrait");
		g_hash_table_insert(label_icon_map, "Page Set_up", "gtk-page-setup");
		g_hash_table_insert(label_icon_map, "_Paste", "edit-paste");
		g_hash_table_insert(label_icon_map, "_Preferences", "gtk-preferences");
		g_hash_table_insert(label_icon_map, "_Print", "document-print");
		g_hash_table_insert(label_icon_map, "Print Pre_view", "document-print-preview");
		g_hash_table_insert(label_icon_map, "_Properties", "document-properties");
		g_hash_table_insert(label_icon_map, "_Quit", "application-exit");
		g_hash_table_insert(label_icon_map, "_Redo", "edit-redo");
		g_hash_table_insert(label_icon_map, "_Refresh", "view-refresh");
		g_hash_table_insert(label_icon_map, "_Remove", "list-remove");
		g_hash_table_insert(label_icon_map, "_Revert", "document-revert");
		g_hash_table_insert(label_icon_map, "_Save", "document-save");
		g_hash_table_insert(label_icon_map, "Save _As", "document-save-as");
		g_hash_table_insert(label_icon_map, "Select _All", "edit-select-all");
		g_hash_table_insert(label_icon_map, "_Color", "gtk-select-color");
		g_hash_table_insert(label_icon_map, "_Font", "gtk-select-font");
		g_hash_table_insert(label_icon_map, "_Ascending", "view-sort-ascending");
		g_hash_table_insert(label_icon_map, "_Descending", "view-sort-descending");
		g_hash_table_insert(label_icon_map, "_Spell Check", "tools-check-spelling");
		g_hash_table_insert(label_icon_map, "_Stop", "process-stop");
		g_hash_table_insert(label_icon_map, "_Strikethrough", "format-text-strikethrough");
		g_hash_table_insert(label_icon_map, "_Undelete", "gtk-undelete");
		g_hash_table_insert(label_icon_map, "_Underline", "format-text-underline");
		g_hash_table_insert(label_icon_map, "_Undo", "edit-undo");
		g_hash_table_insert(label_icon_map, "_Yes", "gtk-yes");
		g_hash_table_insert(label_icon_map, "_Normal Size", "zoom-original");
		g_hash_table_insert(label_icon_map, "Best _Fit", "zoom-fit-best");
		g_hash_table_insert(label_icon_map, "Zoom _In", "zoom-in");
		g_hash_table_insert(label_icon_map, "Zoom _Out", "zoom-out");
	}

	const gchar *csd_env = g_getenv("BLUECURVE_NO_CSD");
	if (csd_env) {
		if (g_strcmp0(csd_env, "1") == 0)
			no_csd = TRUE;
		else if (g_strcmp0(csd_env, "0") != 0)
			g_warning("Invalid option for BLUECURVE_NO_CSD environment variable.");
	}

	if (settings) {
		// Apply some settings to make GTK 3 behave more like GTK 2
		g_object_set(
			settings,
			"gtk-primary-button-warps-slider", FALSE,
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
