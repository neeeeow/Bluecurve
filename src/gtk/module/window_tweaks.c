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
#include "module.h"

#define MNEMONICS_IDLE_DATA_KEY "bluecurve-mnemonics-idle"
#define HEADERBAR_STATE_DATA_KEY "bluecurve-headerbar-state"

typedef struct {
	gpointer window;
	gchar *title;
	gchar *subtitle;
} HeaderBarState;

static void (*orig_window_realize)(GtkWidget *widget);
static void window_realize(GtkWidget *widget);

static void on_mnemonics_visible_change(GObject *object, GParamSpec *pspec, gpointer user_data);
static gboolean restore_mnemonics_visible(gpointer user_data);
static void cancel_mnemonics_idle(gpointer data);
static void on_window_destroy(GtkWidget *widget, gpointer user_data);
static void disable_csd(GtkWindow *window);
static void csd_titlebar_foreach(GtkWidget *widget, gpointer data);
static void tweak_headerbar(GtkHeaderBar *bar, GtkWindow *window);
static void headerbar_state_free(gpointer data);
static void update_window_title(HeaderBarState *state);
static void on_headerbar_text_change(GObject *object, GParamSpec *pspec, gpointer user_data);
static void on_headerbar_show_close_button_change(GObject *object, GParamSpec *pspec, gpointer user_data);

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

	// Force mnemonics to always be displayed (avoid setting mnemonics_visible_set
	// while already TRUE, which suppresses GTK's post-map redraw in gtk_window_map())
	if (!gtk_window_get_mnemonics_visible(window))
		gtk_window_set_mnemonics_visible(window, TRUE);
	if (!g_signal_handler_find(window, G_SIGNAL_MATCH_FUNC, 0, 0, NULL,
	                           G_CALLBACK(on_mnemonics_visible_change), NULL)) {
		g_signal_connect(window, "notify::mnemonics-visible",
		                 G_CALLBACK(on_mnemonics_visible_change), NULL);
		g_signal_connect(window, "destroy",
		                 G_CALLBACK(on_window_destroy), NULL);
	}

	orig_window_realize(widget);
}

static void
cancel_mnemonics_idle(gpointer data)
{
	const guint id = GPOINTER_TO_UINT(data);
	if (id)
		g_source_remove(id);
}

static void
on_window_destroy(GtkWidget *widget, gpointer user_data)
{
	(void)user_data;
	g_signal_handlers_disconnect_by_func(widget, G_CALLBACK(on_mnemonics_visible_change), NULL);
	g_object_set_data(G_OBJECT(widget), MNEMONICS_IDLE_DATA_KEY, NULL);
}

static gboolean
restore_mnemonics_visible(gpointer user_data)
{
	GtkWindow *window = GTK_WINDOW(user_data);
	g_object_steal_data(G_OBJECT(window), MNEMONICS_IDLE_DATA_KEY);
	gtk_window_set_mnemonics_visible(window, TRUE);
	return G_SOURCE_REMOVE;
}

static void
on_mnemonics_visible_change(GObject *object, GParamSpec *pspec, gpointer user_data)
{
	(void)pspec;
	(void)user_data;

	GtkWindow *window = GTK_WINDOW(object);
	if (!gtk_widget_in_destruction(GTK_WIDGET(window)) &&
	    !gtk_window_get_mnemonics_visible(window) &&
	    !g_object_get_data(object, MNEMONICS_IDLE_DATA_KEY)) {
		const guint id = g_idle_add_full(G_PRIORITY_HIGH_IDLE, restore_mnemonics_visible, window, NULL);
		g_object_set_data_full(object, MNEMONICS_IDLE_DATA_KEY, GUINT_TO_POINTER(id), cancel_mnemonics_idle);
	}
}

static void
disable_csd(GtkWindow *window)
{
	/*
	  This function disables the CSDs (if enabled) for a given GtkWindow
	*/
	if (gtk_window_get_window_type(window) != GTK_WINDOW_TOPLEVEL ||
	    !gtk_window_get_decorated(window) ||
	    GTK_IS_ASSISTANT(window))
		return;

	// libhandy and Firefox windows do not support disabling CSDs, so we need to check for that
	if (g_type_from_name("MozContainer"))
		return;

	const GType hdy_window_type = g_type_from_name("HdyWindow");
	const GType hdy_app_window_type = g_type_from_name("HdyApplicationWindow");
	if ((hdy_window_type && G_TYPE_CHECK_INSTANCE_TYPE(window, hdy_window_type)) ||
	    (hdy_app_window_type && G_TYPE_CHECK_INSTANCE_TYPE(window, hdy_app_window_type)))
		return;

	GtkWidget *titlebar = gtk_window_get_titlebar(window);
	if (!titlebar)
		return;

	// Save focus and default widgets before unparenting the titlebar or contents
	GtkWidget *focus_widget = gtk_window_get_focus(window);
	GtkWidget *default_widget = gtk_window_get_default_widget(window);
	if (focus_widget)
		g_object_ref(focus_widget);
	if (default_widget)
		g_object_ref(default_widget);

	g_object_ref(titlebar);
	gtk_window_set_titlebar(window, NULL);
	gtk_style_context_remove_class(gtk_widget_get_style_context(GTK_WIDGET(window)), "solid-csd"); // gtk 3 never clears this...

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

	if (focus_widget) {
		if (gtk_widget_is_ancestor(focus_widget, GTK_WIDGET(window)))
			gtk_window_set_focus(window, focus_widget);
		g_object_unref(focus_widget);
	}
	if (default_widget) {
		if (gtk_widget_is_ancestor(default_widget, GTK_WIDGET(window)))
			gtk_window_set_default(window, default_widget);
		g_object_unref(default_widget);
	}

	csd_titlebar_foreach(titlebar, window);

	g_object_unref(titlebar);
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
		g_object_remove_weak_pointer(G_OBJECT(state->window), &state->window);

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

	// Remove minimise/maximise/close buttons and keep them hidden
	gtk_header_bar_set_show_close_button(bar, FALSE);
	if (!g_signal_handler_find(bar, G_SIGNAL_MATCH_FUNC, 0, 0, NULL,
	                           G_CALLBACK(on_headerbar_show_close_button_change), NULL))
		g_signal_connect(bar, "notify::show-close-button",
		                 G_CALLBACK(on_headerbar_show_close_button_change), NULL);

	if (g_object_get_data(G_OBJECT(bar), HEADERBAR_STATE_DATA_KEY))
		return;

	const gchar *current_window_title = gtk_window_get_title(window);
	const gchar *headerbar_title = gtk_header_bar_get_title(bar);
	const gchar *headerbar_subtitle = gtk_header_bar_get_subtitle(bar);

	if ((headerbar_title || headerbar_subtitle) && g_strcmp0(current_window_title, headerbar_title) == 0) {
		HeaderBarState *state = g_new0(HeaderBarState, 1);
		state->window = window;
		g_object_add_weak_pointer(G_OBJECT(window), &state->window);
		state->title = g_strdup(headerbar_title);
		state->subtitle = g_strdup(headerbar_subtitle);

		g_object_set(bar, "title", NULL, "subtitle", NULL, NULL);

		g_signal_connect(bar, "notify::title", G_CALLBACK(on_headerbar_text_change), state);
		g_signal_connect(bar, "notify::subtitle", G_CALLBACK(on_headerbar_text_change), state);
		g_object_set_data_full(G_OBJECT(bar), HEADERBAR_STATE_DATA_KEY, state, headerbar_state_free);

		update_window_title(state);
	}
}

static void
update_window_title(HeaderBarState *state)
{
	if (!state->window)
		return;

	const gchar *app_name = g_get_application_name();
	const gboolean has_title = state->title && *state->title;
	const gboolean has_subtitle = state->subtitle && *state->subtitle;
	GString *window_name = g_string_new(NULL);

	if (has_title && has_subtitle)
		g_string_printf(window_name, "%s (%s)", state->title, state->subtitle);
	else if (has_title)
		g_string_append(window_name, state->title);
	else if (has_subtitle)
		g_string_append(window_name, state->subtitle);

	const gchar *tail = has_title ? state->title : (has_subtitle ? state->subtitle : NULL);
	if (app_name && *app_name && (!tail || !g_str_has_suffix(tail, app_name))) {
		if (window_name->len > 0)
			g_string_append(window_name, " - ");
		g_string_append(window_name, app_name);
	}

	if (window_name->len > 0)
		gtk_window_set_title(GTK_WINDOW(state->window), window_name->str);

	g_string_free(window_name, TRUE);
}

static void
on_headerbar_text_change(GObject *object, GParamSpec *pspec, gpointer user_data)
{
	GtkHeaderBar *bar = GTK_HEADER_BAR(object);
	HeaderBarState *state = user_data;

	if (!state || !state->window)
		return;

	gchar **field = (g_strcmp0(pspec->name, "title") == 0) ? &state->title : &state->subtitle;
	g_clear_pointer(field, g_free);
	g_object_get(bar, pspec->name, field, NULL);

	if (*field) {
		g_signal_handlers_block_by_func(bar, G_CALLBACK(on_headerbar_text_change), state);
		g_object_set(bar, pspec->name, NULL, NULL);
		g_signal_handlers_unblock_by_func(bar, G_CALLBACK(on_headerbar_text_change), state);
	}

	update_window_title(state);
}

static void
on_headerbar_show_close_button_change(GObject *object, GParamSpec *pspec, gpointer user_data)
{
	(void)pspec;
	(void)user_data;

	GtkHeaderBar *bar = GTK_HEADER_BAR(object);
	if (gtk_header_bar_get_show_close_button(bar))
		gtk_header_bar_set_show_close_button(bar, FALSE);
}
