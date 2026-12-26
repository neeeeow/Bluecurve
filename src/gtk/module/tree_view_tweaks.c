/*
  Bluecurve GTK 3 module
  GtkTreeView tweaks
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
#include "tree_view_tweaks.h"

static void (*orig_tree_view_constructed)(GObject *obj);
static void tree_view_constructed(GObject *obj);

static gboolean (*orig_tree_view_draw)(GtkWidget *widget, cairo_t *cr);
static gboolean tree_view_draw(GtkWidget *widget, cairo_t *cr);

static gboolean advance_visible_row(GtkTreeView *tree_view, GtkTreeModel *model, GtkTreePath *path, GtkTreeIter *iter);
static gboolean find_row_parity(GtkTreeView *tree_view, GtkTreeModel *model, GtkTreePath *target_path);
static void render_row_background(GtkStyleContext *context, cairo_t *cr, const gchar *class1, const gchar *class2, gint x, gint y, gint width, gint height);

void
override_tree_view_class(void)
{
	// Retrieve the necessary classes
	GObjectClass *tree_view_class = g_type_class_ref(GTK_TYPE_TREE_VIEW);
	GtkWidgetClass *tree_view_widget_class = GTK_WIDGET_CLASS(tree_view_class);

	// Override constructed to apply a custom class name
	orig_tree_view_constructed = tree_view_class->constructed;
	tree_view_class->constructed = tree_view_constructed;

	// Override draw to apply our alternating row colours
	orig_tree_view_draw = tree_view_widget_class->draw;
	tree_view_widget_class->draw = tree_view_draw;

	g_type_class_unref(tree_view_class);
}

static void
tree_view_constructed(GObject *obj)
{
	orig_tree_view_constructed(obj);
	gtk_style_context_add_class(gtk_widget_get_style_context(GTK_WIDGET(obj)), "gtk2treeview"); // class to identify our custom treeview
}

static gboolean
advance_visible_row(GtkTreeView *tree_view, GtkTreeModel *model, GtkTreePath *path, GtkTreeIter *iter)
{
	GtkTreeIter child;
	if (gtk_tree_view_row_expanded(tree_view, path) && gtk_tree_model_iter_children(model, &child, iter)) {
		*iter = child;
		gtk_tree_path_down(path);
		return TRUE;
	}

	for (;;) {
		GtkTreeIter cur = *iter;
		if (gtk_tree_model_iter_next(model, iter)) {
			gtk_tree_path_next(path);
			return TRUE;
		}

		GtkTreeIter parent;
		if (gtk_tree_path_get_depth(path) > 1 && gtk_tree_model_iter_parent(model, &parent, &cur)) {
			*iter = parent;
			gtk_tree_path_up(path);
		} else {
			return FALSE;
		}
	}
}

static gboolean
find_row_parity(GtkTreeView *tree_view, GtkTreeModel *model, GtkTreePath *target_path)
{
	// Mirrors GTK 2's _gtk_rbtree_node_find_parity(): 0-based visual row parity
	if (gtk_tree_model_get_flags(model) & GTK_TREE_MODEL_LIST_ONLY) {
		const gint *indices = gtk_tree_path_get_indices(target_path);
		return indices ? ((indices[0] & 1) != 0) : FALSE;
	}

	GtkTreeIter iter;
	if (!gtk_tree_model_get_iter_first(model, &iter))
		return FALSE;

	GtkTreePath *path = gtk_tree_path_new_first();
	gboolean parity = FALSE;
	while (gtk_tree_path_compare(path, target_path) < 0) {
		if (!advance_visible_row(tree_view, model, path, &iter))
			break;
		parity = !parity;
	}

	gtk_tree_path_free(path);
	return parity;
}

static void
render_row_background(GtkStyleContext *context, cairo_t *cr, const gchar *class1, const gchar *class2, gint x, gint y, gint width, gint height)
{
	gtk_style_context_save(context);
	gtk_style_context_add_class(context, class1);
	if (class2)
		gtk_style_context_add_class(context, class2);
	gtk_render_background(context, cr, x, y, width, height);
	gtk_style_context_restore(context);
}

static gboolean
tree_view_draw(GtkWidget *widget, cairo_t *cr)
{
	GtkTreeView *tree_view = GTK_TREE_VIEW(widget);
	GdkWindow *bin_window = gtk_tree_view_get_bin_window(tree_view);
	if (!bin_window || !gtk_cairo_should_draw_window(cr, bin_window))
		return orig_tree_view_draw(widget, cr);

	const gint bin_w = gdk_window_get_width(bin_window);
	const gint bin_h = gdk_window_get_height(bin_window);

	cairo_save(cr);
	gtk_cairo_transform_to_window(cr, widget, bin_window);
	cairo_rectangle(cr, 0, 0, bin_w, bin_h);
	cairo_clip(cr);

	// Fill the bin window with the even-row base colour (covers even rows and empty space below rows)
	GtkStyleContext *context = gtk_widget_get_style_context(widget);
	render_row_background(context, cr, "even-row", NULL, 0, 0, bin_w, bin_h);

	GtkTreeModel *model = gtk_tree_view_get_model(tree_view);
	if (model) {
		gint n_visible_columns = 0;
		GtkTreeViewColumn *sorted_column = NULL;

		GList *columns = gtk_tree_view_get_columns(tree_view);
		for (GList *l = columns; l; l = l->next) {
			GtkTreeViewColumn *col = GTK_TREE_VIEW_COLUMN(l->data);
			if (!gtk_tree_view_column_get_visible(col))
				continue;

			n_visible_columns++;
			if (!sorted_column && gtk_tree_view_column_get_sort_indicator(col))
				sorted_column = col;
		}
		g_list_free(columns);

		// Mirror GTK 2's row rules and sorted-column shading (sorted column shaded when >= 3 visible columns)
		const gboolean draw_rules = (n_visible_columns > 1);
		const gboolean draw_sorted = (sorted_column != NULL && n_visible_columns >= 3);

		GtkTreePath *start_path = NULL;
		GtkTreePath *end_path = NULL;
		if ((draw_rules || draw_sorted) &&
		    gtk_tree_view_get_visible_range(tree_view, &start_path, &end_path)) {
			GtkTreeIter iter;
			if (gtk_tree_model_get_iter(model, &iter, start_path)) {
				gboolean parity = find_row_parity(tree_view, model, start_path);

				GdkRectangle sorted_rect = { 0 };
				if (draw_sorted)
					gtk_tree_view_get_background_area(tree_view, start_path, sorted_column, &sorted_rect);

				GtkTreePath *path = gtk_tree_path_copy(start_path);
				for (;;) {
					GdkRectangle row_rect;
					gtk_tree_view_get_background_area(tree_view, path, NULL, &row_rect);

					if (draw_rules && parity)
						render_row_background(context, cr, "odd-row", NULL, 0, row_rect.y, bin_w, row_rect.height);

					if (draw_sorted && sorted_rect.width > 0) {
						if (draw_rules && parity)
							render_row_background(context, cr, "odd-row", "sorted", sorted_rect.x, row_rect.y, sorted_rect.width, row_rect.height);
						else
							render_row_background(context, cr, "even-row", "sorted", sorted_rect.x, row_rect.y, sorted_rect.width, row_rect.height);
					}

					if (gtk_tree_path_compare(path, end_path) >= 0)
						break;
					if (!advance_visible_row(tree_view, model, path, &iter))
						break;
					parity = !parity;
				}
				gtk_tree_path_free(path);
			}

			gtk_tree_path_free(start_path);
			gtk_tree_path_free(end_path);
		}
	}

	cairo_restore(cr);

	return orig_tree_view_draw(widget, cr);
}
