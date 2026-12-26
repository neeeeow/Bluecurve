case ":${GTK3_MODULES:-}:" in
    *:bluecurve-gtk-module:*) ;;
    *) export GTK3_MODULES="${GTK3_MODULES:+$GTK3_MODULES:}bluecurve-gtk-module" ;;
esac
