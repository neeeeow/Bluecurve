/*
  Bluecurve GTK 3 module
  GtkButton tweaks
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
#include "module.h"

#define BUTTON_IMAGE_DATA_KEY "bluecurve-button-image"

static void (*orig_button_realize)(GtkWidget *widget);
static void button_realize(GtkWidget *widget);

static void on_button_label_change(GObject *object, GParamSpec *pspec, gpointer user_data);
static void add_button_image(GtkButton *button);

void
override_button_class(void)
{
	GtkWidgetClass *button_class = GTK_WIDGET_CLASS(g_type_class_ref(GTK_TYPE_BUTTON));
	orig_button_realize = button_class->realize;
	button_class->realize = button_realize;
	g_type_class_unref(button_class);
}

static void
button_realize(GtkWidget *widget)
{
	if (!GTK_IS_CHECK_BUTTON(widget) &&
	    !GTK_IS_LINK_BUTTON(widget) &&
	    !GTK_IS_MENU_BUTTON(widget)) {
		GtkButton *button = GTK_BUTTON(widget);

		add_button_image(button);

		if (!g_signal_handler_find(button, G_SIGNAL_MATCH_FUNC, 0, 0, NULL,
		                           G_CALLBACK(on_button_label_change), NULL))
			g_signal_connect(button, "notify::label", G_CALLBACK(on_button_label_change), NULL);
	}

	orig_button_realize(widget);
}

static void
on_button_label_change(GObject *object, GParamSpec *pspec, gpointer user_data)
{
	(void)pspec;
	(void)user_data;
	add_button_image(GTK_BUTTON(object));
}

static void
add_button_image(GtkButton *button)
{
	/*
	  Checks the button's label and applies the image corresponding to the button's label
	*/
	GtkWidget *existing = gtk_button_get_image(button);
	if (existing && !g_object_get_data(G_OBJECT(existing), BUTTON_IMAGE_DATA_KEY))
		return; // App supplied its own icon, don't overwrite it

	if (!existing) {
		GtkWidget *child = gtk_bin_get_child(GTK_BIN(button));
		if (child && !GTK_IS_LABEL(child))
			return; // App replaced the button's child with a custom widget
	}

	const gchar *icon_name = lookup_label_icon(gtk_button_get_label(button));
	if (icon_name) {
		if (GTK_IS_IMAGE(existing)) {
			const gchar *cur_icon = NULL;
			if (gtk_image_get_storage_type(GTK_IMAGE(existing)) == GTK_IMAGE_ICON_NAME)
				gtk_image_get_icon_name(GTK_IMAGE(existing), &cur_icon, NULL);
			if (g_strcmp0(cur_icon, icon_name) != 0)
				gtk_image_set_from_icon_name(GTK_IMAGE(existing), icon_name, GTK_ICON_SIZE_BUTTON);
			return;
		}

		GtkWidget *image = gtk_image_new_from_icon_name(icon_name, GTK_ICON_SIZE_BUTTON);
		g_object_set_data(G_OBJECT(image), BUTTON_IMAGE_DATA_KEY, GINT_TO_POINTER(1));
		gtk_button_set_image(button, image);
	} else if (existing) {
		// Clear stale module-managed icon if label changed to a non-matching string
		gtk_button_set_image(button, NULL);
	}
}
