#include "ui/components/accessible.hpp"

namespace shelly::ui {

  void set_accessible_label(Gtk::Widget& widget, const Glib::ustring& label) {
    gtk_accessible_update_property(GTK_ACCESSIBLE(widget.gobj()), GTK_ACCESSIBLE_PROPERTY_LABEL, label.c_str(), -1);
  }

  void set_labelled_by(Gtk::Widget& widget, Gtk::Widget& label, Gtk::Widget* description) {
    // A relation that takes a list is given its references one by one, ended by nullptr.
    gtk_accessible_update_relation(
        GTK_ACCESSIBLE(widget.gobj()), GTK_ACCESSIBLE_RELATION_LABELLED_BY, label.gobj(), nullptr, -1
    );
    if (description != nullptr) {
      gtk_accessible_update_relation(
          GTK_ACCESSIBLE(widget.gobj()), GTK_ACCESSIBLE_RELATION_DESCRIBED_BY, description->gobj(), nullptr, -1
      );
    }
  }

} // namespace shelly::ui
