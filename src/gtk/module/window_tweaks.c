/*
  Bluecurve GTK 3 module
  GtkWindow tweaks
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
#include "window_tweaks.h"

typedef struct {
	GtkWindow *window;
	gchar *title;
	gchar *subtitle;
	gulong title_change_handler;
	gulong subtitle_change_handler;
} HeaderBarState;

static void (*orig_window_realize)(GtkWidget *widget);
static void window_realize(GtkWidget *widget);

static void disable_csd(GtkWindow *window);
static void csd_titlebar_foreach(GtkWidget *widget, gpointer data);
static void tweak_headerbar(GtkHeaderBar *bar, GtkWindow *window);
static void headerbar_state_free(gpointer data);
static void update_window_title(HeaderBarState *state);
static void on_headerbar_title_change(GObject *object, GParamSpec *pspec, gpointer user_data);
static void on_headerbar_subtitle_change(GObject *object, GParamSpec *pspec, gpointer user_data);

void
override_window_class(void)
{
	// Retrieve the GtkWidgetClass
	GtkWidgetClass *window_class = GTK_WIDGET_CLASS(g_type_class_ref(GTK_TYPE_WINDOW));

	// Store the original realize function and replace it
	orig_window_realize = window_class->realize;
	window_class->realize = window_realize;

	g_type_class_unref(window_class);
}

static void
window_realize(GtkWidget *widget)
{
	disable_csd(GTK_WINDOW(widget));

	orig_window_realize(widget);
}

static void
disable_csd(GtkWindow *window)
{
	/*
	  This function disables the CSDs (if enabled) for a given GtkWindow
	*/

	// libhandy and Firefox windows do not support disabling CSDs, so we need to check for that
	GType MozContainer_type = g_type_from_name("MozContainer");
	GType HdyWindow_type = g_type_from_name("HdyWindow");

	if (MozContainer_type) {
		return;
	} else if (HdyWindow_type) {
		GtkStyleContext *context = gtk_widget_get_style_context(GTK_WIDGET(window));
		if (gtk_style_context_has_class(context, "unified")) {
			// libhandy windows *always* have the unified class, so if we detect the HdyWindow type
			// and the window has the unified class, it's most likely a libhandy window
			return;
		}
	}

	GtkWidget *titlebar = gtk_window_get_titlebar(window);

	if (titlebar) {
		g_object_ref(titlebar);

		gtk_window_set_titlebar(window, NULL);

		GtkWidget *window_contents = gtk_bin_get_child(GTK_BIN(window)); // The contents of the window (excluding titlebar)

		if (window_contents) {
			g_object_ref(window_contents);

			// Create a new box to store the titlebar and the window's contents
			GtkWidget *window_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

			// Add the titlebar to this box
			gtk_box_pack_start(GTK_BOX(window_box), titlebar, FALSE, FALSE, 0);

			// Place the window's contents in to the same box where the titlebar is located
			gtk_container_remove(GTK_CONTAINER(window), window_contents);
			gtk_box_pack_start(GTK_BOX(window_box), window_contents, TRUE, TRUE, 0);

			// Add this new box as the child of the window
			gtk_container_add(GTK_CONTAINER(window), window_box);
			gtk_widget_show(window_box);

			g_object_unref(window_contents);
		} else {
			// Whilst a window *should* always have contents, in the case that it doesn't just set the
			// titlebar as the child of the window
			gtk_container_add(GTK_CONTAINER(window), titlebar);
		}

		g_object_unref(titlebar);

		if (GTK_IS_HEADER_BAR(titlebar)) {
			tweak_headerbar(GTK_HEADER_BAR(titlebar), window);
		} else if (GTK_IS_CONTAINER(titlebar)) {
			// Some applications (e.g. gedit) wrap the headerbar inside another container
			gtk_container_foreach(GTK_CONTAINER(titlebar), csd_titlebar_foreach, window);
		}
	}
}

static void
csd_titlebar_foreach(GtkWidget *widget, gpointer data)
{
	if (GTK_IS_HEADER_BAR(widget)) {
		tweak_headerbar(GTK_HEADER_BAR(widget), GTK_WINDOW(data));
	} else if (GTK_IS_CONTAINER(widget)) {
		gtk_container_foreach(GTK_CONTAINER(widget), csd_titlebar_foreach, data);
	}
}

static void
headerbar_state_free(gpointer data)
{
	HeaderBarState *state = data;

	if (state->window)
		g_object_remove_weak_pointer(G_OBJECT(state->window), (gpointer *)&state->window);

	g_free(state->title);
	g_free(state->subtitle);
	g_free(state);
}

static void
tweak_headerbar(GtkHeaderBar *bar, GtkWindow *window)
{
	/*
	  Makes the required modifications to the headerbar. Additionally, takes
	  the parent window as the second argument
	*/

	// Remove minimise/maximise/close buttons
	gtk_header_bar_set_show_close_button(bar, FALSE);

	const gchar *current_window_title = gtk_window_get_title(window);
	const gchar *headerbar_title = gtk_header_bar_get_title(bar);
	const gchar *headerbar_subtitle = gtk_header_bar_get_subtitle(bar);

	if (g_strcmp0(current_window_title, headerbar_title) == 0) {
		HeaderBarState *state = g_new0(HeaderBarState, 1);
		state->window = window;
		g_object_add_weak_pointer(G_OBJECT(window), (gpointer *)&state->window);
		state->title = g_strdup(headerbar_title);
		state->subtitle = g_strdup(headerbar_subtitle);

		g_object_set_data_full(G_OBJECT(bar), "bluecurve-headerbar-state", state, headerbar_state_free);

		update_window_title(state);

		if (headerbar_title)
			gtk_header_bar_set_title(bar, NULL);

		if (headerbar_subtitle)
			gtk_header_bar_set_subtitle(bar, NULL);

		state->title_change_handler = g_signal_connect(bar, "notify::title", G_CALLBACK(on_headerbar_title_change), state);
		state->subtitle_change_handler = g_signal_connect(bar, "notify::subtitle", G_CALLBACK(on_headerbar_subtitle_change), state);
	}
}

static void
update_window_title(HeaderBarState *state)
{
	if (!state->window)
		return;

	const gchar *app_name = g_get_application_name();
	gboolean append_app = app_name && g_strcmp0(state->title, app_name) != 0;
	gchar *window_name = NULL;

	if (state->title && state->subtitle) {
		if (append_app)
			window_name = g_strconcat(state->title, " (", state->subtitle, ") - ", app_name, NULL);
		else
			window_name = g_strconcat(state->title, " (", state->subtitle, ")", NULL);
	} else if (state->title) {
		if (append_app)
			window_name = g_strconcat(state->title, " - ", app_name, NULL);
		else
			window_name = g_strdup(state->title);
	} else if (state->subtitle) {
		if (app_name)
			window_name = g_strconcat(state->subtitle, " - ", app_name, NULL);
		else
			window_name = g_strdup(state->subtitle);
	} else if (app_name) {
		window_name = g_strdup(app_name);
	}

	if (window_name) {
		gtk_window_set_title(state->window, window_name);
		g_free(window_name);
	}
}

static void
on_headerbar_title_change(GObject *object, GParamSpec *pspec, gpointer user_data)
{
	(void)pspec;

	GtkHeaderBar *bar = GTK_HEADER_BAR(object);
	HeaderBarState *state = user_data;

	if (!state || !state->window)
		return;

	const gchar *title = gtk_header_bar_get_title(bar);
	g_free(state->title);
	state->title = g_strdup(title);
	update_window_title(state);

	if (title) {
		g_signal_handler_block(bar, state->title_change_handler);
		gtk_header_bar_set_title(bar, NULL);
		g_signal_handler_unblock(bar, state->title_change_handler);
	}
}

static void
on_headerbar_subtitle_change(GObject *object, GParamSpec *pspec, gpointer user_data)
{
	(void)pspec;

	GtkHeaderBar *bar = GTK_HEADER_BAR(object);
	HeaderBarState *state = user_data;

	if (!state || !state->window)
		return;

	const gchar *subtitle = gtk_header_bar_get_subtitle(bar);
	g_free(state->subtitle);
	state->subtitle = g_strdup(subtitle);
	update_window_title(state);

	if (subtitle) {
		g_signal_handler_block(bar, state->subtitle_change_handler);
		gtk_header_bar_set_subtitle(bar, NULL);
		g_signal_handler_unblock(bar, state->subtitle_change_handler);
	}
}
