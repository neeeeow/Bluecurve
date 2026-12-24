/*
  Bluecurve GTK 3 module
  GtkButton tweaks
  Copyright (C) 2027 neeeeow (https://github.com/neeeeow/gtk3-throwback)

  This program is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.	See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program.	If not, see <https://www.gnu.org/licenses/>.
*/

#include <gtk/gtk.h>
#include "button_tweaks.h"

static void (*orig_button_realize)(GtkWidget *widget);
static void button_realize(GtkWidget *widget);

static void on_button_label_change(GObject *object, GParamSpec *pspec, gpointer user_data);
static void add_button_image(GtkButton *button);

void
override_button_class(void)
{
	GtkWidgetClass *button_class = GTK_WIDGET_CLASS(g_type_class_ref(GTK_TYPE_BUTTON));
	orig_button_realize = button_class->realize;
	button_class->realize = button_realize;  // no cast needed
	g_type_class_unref(button_class);
}

static void
button_realize(GtkWidget *widget)
{
	if (!GTK_IS_CHECK_BUTTON(widget)) {
		GtkButton *button = GTK_BUTTON(widget);

		if (!gtk_button_get_image(button))
			add_button_image(button);

		if (!g_signal_handler_find(button, G_SIGNAL_MATCH_FUNC, 0, 0, NULL,
								   G_CALLBACK(on_button_label_change), NULL))
			g_signal_connect(button, "notify::label", G_CALLBACK(on_button_label_change), NULL);
	}

	orig_button_realize(widget);  // no cast needed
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
	const gchar *label = gtk_button_get_label(button);
	if (!label)
		return;
	
	const gchar *icon_name = g_hash_table_lookup(label_icon_map, label);
	if (icon_name) {
		GtkWidget *image = gtk_image_new_from_icon_name(icon_name, GTK_ICON_SIZE_BUTTON);
		gtk_button_set_image(button, image);
		gtk_button_set_always_show_image(button, TRUE);
	} 	
}
