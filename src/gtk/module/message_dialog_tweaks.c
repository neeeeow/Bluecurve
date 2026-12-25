/*
  Bluecurve GTK 3 module
  GtkMessageDialog tweaks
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
#include "message_dialog_tweaks.h"

static void (*orig_message_dialog_realize)(GtkWidget *widget);
static void message_dialog_realize(GtkWidget *widget);

static void add_message_dialog_image(GtkMessageDialog *dialog);
static void align_message_dialog_text(GtkWidget *widget, gpointer data);

void
override_message_dialog_class(void)
{
	GtkWidgetClass *message_dialog_class = GTK_WIDGET_CLASS(g_type_class_ref(GTK_TYPE_MESSAGE_DIALOG));
	orig_message_dialog_realize = message_dialog_class->realize;
	message_dialog_class->realize = message_dialog_realize;
	g_type_class_unref(message_dialog_class);
}

static void
message_dialog_realize(GtkWidget *widget)
{
	GtkMessageDialog *dialog = GTK_MESSAGE_DIALOG(widget);

	// Add an image to the dialog if needed
	add_message_dialog_image(dialog);

	// Update spacing and border width of first GtkBox child of message dialog
	GtkWidget *content_area = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
	if (GTK_IS_BOX(content_area)) {
		gtk_box_set_spacing(GTK_BOX(content_area), 22);
		gtk_container_set_border_width(GTK_CONTAINER(content_area), 12);
	}

	// Update button layout and spacing
	G_GNUC_BEGIN_IGNORE_DEPRECATIONS
	GtkWidget *action_area = gtk_dialog_get_action_area(GTK_DIALOG(dialog));
	G_GNUC_END_IGNORE_DEPRECATIONS
	if (GTK_IS_BUTTON_BOX(action_area)) {
		gtk_button_box_set_layout(GTK_BUTTON_BOX(action_area), GTK_BUTTONBOX_END);
		gtk_box_set_spacing(GTK_BOX(action_area), 6);
		gtk_container_set_border_width(GTK_CONTAINER(action_area), 0);
	}

	// Iterate over the children of the message_area and change their alignment
	GtkWidget *message_area = gtk_message_dialog_get_message_area(dialog);
	if (GTK_IS_BOX(message_area)) {
		gtk_box_set_spacing(GTK_BOX(message_area), 12);
		gtk_container_foreach(GTK_CONTAINER(message_area), align_message_dialog_text, NULL);

		GtkWidget *message_area_parent = gtk_widget_get_parent(message_area);
		if (GTK_IS_BOX(message_area_parent)) {
			g_object_set(G_OBJECT(message_area_parent), "margin", 0, NULL);
			gtk_container_set_border_width(GTK_CONTAINER(message_area_parent), 0);
			gtk_box_set_spacing(GTK_BOX(message_area_parent), 12);
		}
	}

	orig_message_dialog_realize(widget);
}

static void
add_message_dialog_image(GtkMessageDialog *dialog)
{
	static const gchar * const dialog_icons[] = {
		[GTK_MESSAGE_INFO]     = "dialog-information",
		[GTK_MESSAGE_WARNING]  = "dialog-warning",
		[GTK_MESSAGE_QUESTION] = "dialog-question",
		[GTK_MESSAGE_ERROR]    = "dialog-error",
	};

	G_GNUC_BEGIN_IGNORE_DEPRECATIONS
	if (gtk_message_dialog_get_image(dialog))
		return;

	gint message_type = GTK_MESSAGE_OTHER;
	g_object_get(dialog, "message-type", &message_type, NULL);
	if (message_type < 0 || (gsize)message_type >= G_N_ELEMENTS(dialog_icons))
		return;

	const gchar *icon_name = dialog_icons[message_type];
	if (!icon_name)
		return;

	GtkWidget *image = gtk_image_new_from_icon_name(icon_name, GTK_ICON_SIZE_DIALOG);
	g_object_freeze_notify(G_OBJECT(dialog));
	gtk_message_dialog_set_image(dialog, image);
	// Restore message-type since gtk_message_dialog_set_image() resets it to GTK_MESSAGE_OTHER
	g_object_set(dialog, "message-type", message_type, NULL);
	g_object_thaw_notify(G_OBJECT(dialog));
	gtk_widget_set_visible(image, TRUE);
	G_GNUC_END_IGNORE_DEPRECATIONS
}

static void
align_message_dialog_text(GtkWidget *widget, gpointer data)
{
	(void)data;
	if (GTK_IS_LABEL(widget)) {
		gtk_widget_set_halign(widget, GTK_ALIGN_START);
		gtk_label_set_xalign(GTK_LABEL(widget), 0.0f);
	}
}
