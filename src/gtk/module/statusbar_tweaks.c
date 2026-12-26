/*
  Bluecurve GTK 3 module
  GtkStatusbar tweaks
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

#define RESIZE_GRIP_DATA_KEY "bluecurve-resize-grip"

static void (*orig_statusbar_constructed)(GObject *obj);
static void statusbar_constructed(GObject *obj);

static void (*orig_statusbar_realize)(GtkWidget *widget);
static void statusbar_realize(GtkWidget *widget);

static void (*orig_statusbar_size_allocate)(GtkWidget *widget, GtkAllocation *allocation);
static void statusbar_size_allocate(GtkWidget *widget, GtkAllocation *allocation);

static void add_resize_grip(GtkStatusbar *statusbar);
static void on_grip_destroy(GtkWidget *grip, gpointer user_data);
static gboolean is_window_resizable(GtkWidget *toplevel);
static gboolean should_show_resize_grip(GtkWidget *statusbar);
static gboolean update_resize_grip(GtkWidget *statusbar);

static gboolean on_grip_mouse_enter(GtkWidget *grip, GdkEventCrossing *event, gpointer user_data);
static gboolean on_grip_press(GtkWidget *grip, GdkEventButton *event, gpointer user_data);

void
override_statusbar_class(void)
{
	// Retrieve the necessary classes
	GObjectClass *statusbar_class = g_type_class_ref(GTK_TYPE_STATUSBAR);
	GtkWidgetClass *statusbar_widget_class = GTK_WIDGET_CLASS(statusbar_class);

	orig_statusbar_constructed = statusbar_class->constructed;
	statusbar_class->constructed = statusbar_constructed;

	orig_statusbar_realize = statusbar_widget_class->realize;
	statusbar_widget_class->realize = statusbar_realize;

	orig_statusbar_size_allocate = statusbar_widget_class->size_allocate;
	statusbar_widget_class->size_allocate = statusbar_size_allocate;

	g_type_class_unref(statusbar_class);
}

static void
statusbar_constructed(GObject *obj)
{
	orig_statusbar_constructed(obj);

	GtkStatusbar *statusbar = GTK_STATUSBAR(obj);

	// Set status bar margin to 0 before initial layout
	g_object_set(G_OBJECT(statusbar), "margin", 0, NULL);

	GtkWidget *message_area = gtk_statusbar_get_message_area(statusbar);
	if (message_area)
		g_object_set(G_OBJECT(message_area), "margin", 0, NULL);

	add_resize_grip(statusbar);
}

static void
statusbar_realize(GtkWidget *widget)
{
	orig_statusbar_realize(widget);

	// The initial size_allocate often runs before realize, so check visibility now
	update_resize_grip(widget);
}

static void
statusbar_size_allocate(GtkWidget *widget, GtkAllocation *allocation)
{
	orig_statusbar_size_allocate(widget, allocation);

	if (update_resize_grip(widget))
		// Re-allocate immediately so the newly shown/hidden grip isn't stuck at 1x1
		orig_statusbar_size_allocate(widget, allocation);
}

static gboolean
update_resize_grip(GtkWidget *statusbar)
{
	GtkWidget *grip = g_object_get_data(G_OBJECT(statusbar), RESIZE_GRIP_DATA_KEY);
	if (!GTK_IS_WIDGET(grip))
		return FALSE;

	const gboolean show = should_show_resize_grip(statusbar);
	if (gtk_widget_get_visible(grip) == show)
		return FALSE;

	gtk_widget_set_visible(grip, show);
	if (show) {
		// Measure the newly shown grip before re-allocating to avoid GTK's unmeasured allocation warning
		GtkRequisition req;
		gtk_widget_get_preferred_size(grip, &req, NULL);
	}
	return TRUE;
}

static gboolean
is_window_resizable(GtkWidget *toplevel)
{
	if (!GTK_IS_WINDOW(toplevel) ||
	    gtk_window_get_window_type(GTK_WINDOW(toplevel)) != GTK_WINDOW_TOPLEVEL ||
	    !gtk_window_get_resizable(GTK_WINDOW(toplevel)))
		return FALSE;

	GdkWindow *gdk_win = gtk_widget_get_window(toplevel);
	if (gdk_win && (gdk_window_get_state(gdk_win) & (GDK_WINDOW_STATE_MAXIMIZED | GDK_WINDOW_STATE_FULLSCREEN)))
		return FALSE;

	return TRUE;
}

static gboolean
should_show_resize_grip(GtkWidget *statusbar)
{
	if (!gtk_widget_get_realized(statusbar))
		return FALSE;

	GtkWidget *toplevel = gtk_widget_get_ancestor(statusbar, GTK_TYPE_WINDOW);
	if (!is_window_resizable(toplevel))
		return FALSE;

	// Compare against the window's content child so CSD shadows don't skew the edge check
	GtkWidget *content = gtk_bin_get_child(GTK_BIN(toplevel));
	if (!content)
		content = toplevel;

	GtkAllocation content_alloc;
	gtk_widget_get_allocation(content, &content_alloc);
	if (content_alloc.width <= 1 || content_alloc.height <= 1)
		return FALSE;

	gint x = 0, y = 0;
	if (!gtk_widget_translate_coordinates(statusbar, content, 0, 0, &x, &y))
		return FALSE;

	GtkAllocation sb_alloc;
	gtk_widget_get_allocation(statusbar, &sb_alloc);

	const gboolean at_bottom = (y + sb_alloc.height) >= content_alloc.height;
	const gboolean at_corner = (gtk_widget_get_direction(statusbar) != GTK_TEXT_DIR_RTL)
		? ((x + sb_alloc.width) >= content_alloc.width)
		: (x <= 0);

	return at_bottom && at_corner;
}

static void
add_resize_grip(GtkStatusbar *statusbar)
{
	/*
	  This function adds the resize grip to a statusbar (initially hidden until
	  statusbar_size_allocate verifies it sits at the bottom corner of the window)
	*/

	// Use a GtkEventBox for the resize grip
	GtkWidget *grip = gtk_event_box_new();

	gtk_widget_set_size_request(grip, 19, 19); // 18px was the grip size in GTK 2, add an extra 1px of padding
	gtk_widget_set_valign(grip, GTK_ALIGN_END);
	gtk_widget_set_name(grip, "resize-grip"); // The grip texture can be set using CSS via the name #resize-grip
	gtk_widget_add_events(grip, GDK_ENTER_NOTIFY_MASK | GDK_BUTTON_PRESS_MASK);
	gtk_widget_set_no_show_all(grip, TRUE);
	gtk_box_pack_end(GTK_BOX(statusbar), grip, FALSE, FALSE, 0); // Add the grip to the statusbar
	// Keep the grip as the first PACK_END child (far-right edge) even for GtkStatusbar
	// subclasses (e.g. PlumaStatusbar) that pack PACK_END widgets in their init(),
	// while leaving index 0 as GtkStatusbar's internal frame
	gtk_box_reorder_child(GTK_BOX(statusbar), grip, 1);

	g_object_set_data(G_OBJECT(statusbar), RESIZE_GRIP_DATA_KEY, grip);
	g_signal_connect_object(grip, "destroy", G_CALLBACK(on_grip_destroy), statusbar, 0);
	g_signal_connect(grip, "enter-notify-event", G_CALLBACK(on_grip_mouse_enter), NULL);
	g_signal_connect(grip, "button-press-event", G_CALLBACK(on_grip_press), NULL);
}

static void
on_grip_destroy(GtkWidget *grip, gpointer user_data)
{
	if (g_object_get_data(G_OBJECT(user_data), RESIZE_GRIP_DATA_KEY) == grip)
		g_object_set_data(G_OBJECT(user_data), RESIZE_GRIP_DATA_KEY, NULL);
}

static gboolean
on_grip_mouse_enter(GtkWidget *grip, GdkEventCrossing *event, gpointer user_data)
{
	(void)event;
	(void)user_data;

	GdkWindow *window = gtk_widget_get_window(grip);
	if (!window)
		return FALSE;

	const GdkCursorType cursor_type = (gtk_widget_get_direction(grip) != GTK_TEXT_DIR_RTL)
		? GDK_BOTTOM_RIGHT_CORNER
		: GDK_BOTTOM_LEFT_CORNER;

	GdkCursor *cursor = gdk_cursor_new_for_display(gdk_window_get_display(window), cursor_type);
	if (cursor) {
		gdk_window_set_cursor(window, cursor);
		g_object_unref(cursor);
	}

	return FALSE;
}

static gboolean
on_grip_press(GtkWidget *grip, GdkEventButton *event, gpointer user_data)
{
	(void)user_data;

	if (event->type == GDK_BUTTON_PRESS && event->button == GDK_BUTTON_PRIMARY) {
		GtkWidget *toplevel = gtk_widget_get_ancestor(grip, GTK_TYPE_WINDOW);
		if (is_window_resizable(toplevel)) {
			const GdkWindowEdge edge = (gtk_widget_get_direction(grip) != GTK_TEXT_DIR_RTL)
				? GDK_WINDOW_EDGE_SOUTH_EAST
				: GDK_WINDOW_EDGE_SOUTH_WEST;

			gtk_window_begin_resize_drag(
				GTK_WINDOW(toplevel),
				edge,
				(gint)event->button,
				(gint)event->x_root,
				(gint)event->y_root,
				event->time
			);
			return TRUE;
		}
	}

	return FALSE;
}
