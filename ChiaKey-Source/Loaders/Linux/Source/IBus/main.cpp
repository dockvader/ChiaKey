//
// main.cpp -- ibus-engine-chiakey
//
// Started by ibus-daemon with --ibus (from chiakey.xml). Without it, it
// registers its own component, for running from a build tree.
//

#include <ibus.h>

#include <cstdio>

#include "ChiaKeyIBusEngine.h"

#ifndef CHIAKEY_VERSION
#define CHIAKEY_VERSION "dev"
#endif
#ifndef CHIAKEY_DATA_DIR
#define CHIAKEY_DATA_DIR "/usr/share/chiakey"
#endif

namespace {

// ibus-daemon went away (logout, ibus exit): leave the main loop and save.
void OnDisconnected(IBusBus*, gpointer) { ibus_quit(); }

}  // namespace

int main(int argc, char** argv) {
  gboolean launchedByIBus = FALSE;
  gboolean showVersion = FALSE;
  GOptionEntry entries[] = {
      {"ibus", 'i', 0, G_OPTION_ARG_NONE, &launchedByIBus, "started by ibus-daemon", nullptr},
      {"version", 'V', 0, G_OPTION_ARG_NONE, &showVersion, "print the version", nullptr},
      {nullptr, 0, 0, G_OPTION_ARG_NONE, nullptr, nullptr, nullptr},
  };
  GOptionContext* options = g_option_context_new("- ChiaKey IBus engine");
  g_option_context_add_main_entries(options, entries, nullptr);
  GError* error = nullptr;
  if (!g_option_context_parse(options, &argc, &argv, &error)) {
    std::fprintf(stderr, "%s\n", error->message);
    g_error_free(error);
    return 2;
  }
  g_option_context_free(options);
  if (showVersion) {
    std::printf("ibus-engine-chiakey %s\n", CHIAKEY_VERSION);
    return 0;
  }

  ibus_init();
  IBusBus* bus = ibus_bus_new();
  g_object_ref_sink(bus);
  if (!ibus_bus_is_connected(bus)) {
    std::fprintf(stderr, "ibus-engine-chiakey: cannot connect to ibus-daemon\n");
    return 1;
  }
  g_signal_connect(bus, "disconnected", G_CALLBACK(OnDisconnected), nullptr);

  IBusFactory* factory = ibus_factory_new(ibus_bus_get_connection(bus));
  g_object_ref_sink(factory);
  ibus_factory_add_engine(factory, "chiakey", CHIAKEY_TYPE_IBUS_ENGINE);

  // Every new input context that chooses "chiakey" gets a ChiaKeyIBusEngine.
  if (launchedByIBus) {
    // ibus-daemon started us from chiakey.xml and waits for this name
    ibus_bus_request_name(bus, "org.freedesktop.IBus.ChiaKey", 0);
  } else {
    IBusComponent* component = ibus_component_new(
        "org.freedesktop.IBus.ChiaKey", "ChiaKey", CHIAKEY_VERSION, "BSD", "ChiaKey contributors",
        "https://github.com/chiakich/ChiaKey", "", "chiakey");
    ibus_component_add_engine(
        component, ibus_engine_desc_new("chiakey", "千秋輸入法", "千秋智慧注音", "zh_TW", "BSD",
                                        "ChiaKey contributors",
                                        CHIAKEY_DATA_DIR "/icons/chiakey.png", "us"));
    ibus_bus_register_component(bus, component);
  }

  ibus_main();
  chiakey_ibus_engine_save_learning();
  g_object_unref(factory);
  g_object_unref(bus);
  return 0;
}
