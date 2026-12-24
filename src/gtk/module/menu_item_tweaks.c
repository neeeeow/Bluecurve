/*
  Bluecurve GTK 3 module
  GtkMenuItem tweaks
  Copyright (C) 2027 neeeeow (https://github.com/neeeeow/gtk3-throwback)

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
#include "menu_item_tweaks.h"

static GObject *(*orig_menu_item_constructor)(GType type, guint n_construct_properties, GObjectConstructParam *construct_properties);
static GObject *menu_item_constructor(GType type, guint n_construct_properties, GObjectConstructParam *construct_properties);

static void (*orig_menu_item_realize)(GtkWidget *widget);
static void menu_item_realize(GtkWidget *widget);

void
override_menu_item_class(void)
{
	// Retrieve the necessary classes
	GObjectClass *menu_item_class = g_type_class_ref(GTK_TYPE_MENU_ITEM);
	GtkWidgetClass *menu_item_widget_class = GTK_WIDGET_CLASS(menu_item_class);

	// Override the constructor to switch a regular menu item to an image menu item
	orig_menu_item_constructor = menu_item_class->constructor;
	menu_item_class->constructor = menu_item_constructor;

	// Override realize to set menu item icons
	orig_menu_item_realize = menu_item_widget_class->realize;
	menu_item_widget_class->realize = menu_item_realize;

	g_type_class_unref(menu_item_class);
}

static GObject *
menu_item_constructor(
	GType type,
	guint n_construct_properties,
	GObjectConstructParam *construct_properties
	)
{
	G_GNUC_BEGIN_IGNORE_DEPRECATIONS
	// Replace GtkMenuItems with GtkImageMenuItems
	if (type == GTK_TYPE_MENU_ITEM) {
		type = GTK_TYPE_IMAGE_MENU_ITEM;
	}

	GObject *obj = orig_menu_item_constructor(type, n_construct_properties, construct_properties);

	if (GTK_IS_IMAGE_MENU_ITEM(obj)) {
		// This is needed to fix a weird bug in some applications (e.g. GIMP)
		gtk_widget_set_visible(GTK_WIDGET(obj), TRUE);
	}
	G_GNUC_END_IGNORE_DEPRECATIONS

	return obj;
}

static void
menu_item_realize(GtkWidget *widget)
{
	G_GNUC_BEGIN_IGNORE_DEPRECATIONS
	// Only attempt to add an image if the menu item is a GtkImageMenuItem and isn't an immediate child of
	// a menu bar
	if (GTK_IS_IMAGE_MENU_ITEM(widget) && !GTK_IS_MENU_BAR(gtk_widget_get_parent(widget))) {
		GtkImageMenuItem *image_item = GTK_IMAGE_MENU_ITEM(widget);
		const gchar *label = gtk_menu_item_get_label(GTK_MENU_ITEM(widget));

		if (label && !gtk_image_menu_item_get_image(image_item)) {
			// Use our hash table to find an icon name that corresponds to our label
			const gchar *icon_name = g_hash_table_lookup(label_icon_map, label);

			if (icon_name) {
				// If an icon name is found, set the menu item image
				GtkWidget *image = gtk_image_new_from_icon_name(icon_name, GTK_ICON_SIZE_MENU);
				gtk_image_menu_item_set_image(image_item, image);
			}
		}
	}
	G_GNUC_END_IGNORE_DEPRECATIONS

	// Call the original menu item realize function
	orig_menu_item_realize(widget);
}
