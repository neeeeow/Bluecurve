/*
  Bluecurve GTK 3 module
  GtkWindow tweaks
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

typedef struct {
	GtkWindow *window;
	gchar *title;
	gchar *subtitle;
	gulong title_change_handler;
	gulong subtitle_change_handler;
} HeaderBarState;

static void (*orig_window_realize)(GtkWidget *widget);
static void window_realize(GtkWidget *widget);

static void on_mnemonics_visible_change(GObject *object, GParamSpec *pspec, gpointer user_data);
static gboolean restore_mnemonics_visible(gpointer user_data);
static void disable_csd(GtkWindow *window);
static void csd_titlebar_foreach(GtkWidget *widget, gpointer data);
static void tweak_headerbar(GtkHeaderBar *bar, GtkWindow *window);
static void headerbar_state_free(gpointer data);
static void update_window_title(HeaderBarState *state);
static void on_headerbar_text_change(GObject *object, GParamSpec *pspec, gpointer user_data);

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
	GtkWindow *window = GTK_WINDOW(widget);

	if (no_csd)
		disable_csd(window);

	// Force mnemonics to always be displayed
	gtk_window_set_mnemonics_visible(window, TRUE);
	if (!g_signal_handler_find(window, G_SIGNAL_MATCH_FUNC, 0, 0, NULL,
	                           G_CALLBACK(on_mnemonics_visible_change), NULL))
		g_signal_connect(window, "notify::mnemonics-visible",
		                 G_CALLBACK(on_mnemonics_visible_change), NULL);

	orig_window_realize(widget);
}

static gboolean
restore_mnemonics_visible(gpointer user_data)
{
	GtkWindow *window = GTK_WINDOW(user_data);
	g_object_set_data(G_OBJECT(window), "bluecurve-mnemonics-idle", NULL);
	if (!gtk_widget_in_destruction(GTK_WIDGET(window)))
		gtk_window_set_mnemonics_visible(window, TRUE);
	return G_SOURCE_REMOVE;
}

static void
on_mnemonics_visible_change(GObject *object, GParamSpec *pspec, gpointer user_data)
{
	(void)pspec;
	(void)user_data;

	GtkWindow *window = GTK_WINDOW(object);
	if (!gtk_window_get_mnemonics_visible(window) &&
	    !g_object_get_data(object, "bluecurve-mnemonics-idle")) {
		g_object_set_data(object, "bluecurve-mnemonics-idle", GINT_TO_POINTER(1));
		g_idle_add_full(G_PRIORITY_HIGH_IDLE, restore_mnemonics_visible,
		                g_object_ref(window), g_object_unref);
	}
}

static void
disable_csd(GtkWindow *window)
{
	/*
	  This function disables the CSDs (if enabled) for a given GtkWindow
	*/

	// libhandy and Firefox windows do not support disabling CSDs, so we need to check for that
	if (g_type_from_name("MozContainer"))
		return;

	if (g_type_from_name("HdyWindow")) {
		GtkStyleContext *context = gtk_widget_get_style_context(GTK_WIDGET(window));
		if (gtk_style_context_has_class(context, "unified"))
			// libhandy windows *always* have the unified class, so if we detect the HdyWindow type
			// and the window has the unified class, it's most likely a libhandy window
			return;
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

		state->title_change_handler = g_signal_connect(bar, "notify::title", G_CALLBACK(on_headerbar_text_change), state);
		state->subtitle_change_handler = g_signal_connect(bar, "notify::subtitle", G_CALLBACK(on_headerbar_text_change), state);
	}
}

static void
update_window_title(HeaderBarState *state)
{
	if (!state->window)
		return;

	const gchar *app_name = g_get_application_name();
	GString *window_name = g_string_new(NULL);

	if (state->title && state->subtitle)
		g_string_printf(window_name, "%s (%s)", state->title, state->subtitle);
	else if (state->title)
		g_string_append(window_name, state->title);
	else if (state->subtitle)
		g_string_append(window_name, state->subtitle);

	if (app_name && g_strcmp0(state->title, app_name) != 0) {
		if (window_name->len > 0)
			g_string_append(window_name, " - ");
		g_string_append(window_name, app_name);
	}

	if (window_name->len > 0)
		gtk_window_set_title(state->window, window_name->str);

	g_string_free(window_name, TRUE);
}

static void
on_headerbar_text_change(GObject *object, GParamSpec *pspec, gpointer user_data)
{
	GtkHeaderBar *bar = GTK_HEADER_BAR(object);
	HeaderBarState *state = user_data;

	if (!state || !state->window)
		return;

	const gboolean is_title = (g_strcmp0(pspec->name, "title") == 0);
	const gchar *text = is_title ? gtk_header_bar_get_title(bar) : gtk_header_bar_get_subtitle(bar);
	gchar **field = is_title ? &state->title : &state->subtitle;

	g_free(*field);
	*field = g_strdup(text);
	update_window_title(state);

	if (text) {
		const gulong handler = is_title ? state->title_change_handler : state->subtitle_change_handler;
		g_signal_handler_block(bar, handler);
		if (is_title)
			gtk_header_bar_set_title(bar, NULL);
		else
			gtk_header_bar_set_subtitle(bar, NULL);
		g_signal_handler_unblock(bar, handler);
	}
}
