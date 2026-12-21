//
// ChiaKeyIBusEngine.h
//

#ifndef CHIAKEY_IBUS_ENGINE_H_
#define CHIAKEY_IBUS_ENGINE_H_

#include <ibus.h>

G_BEGIN_DECLS

typedef struct _ChiaKeyIBusEngine ChiaKeyIBusEngine;
typedef struct _ChiaKeyIBusEngineClass ChiaKeyIBusEngineClass;

#define CHIAKEY_TYPE_IBUS_ENGINE (chiakey_ibus_engine_get_type())
GType chiakey_ibus_engine_get_type(void);

G_END_DECLS

// Writes learning a busy database put off; called before the process exits.
void chiakey_ibus_engine_save_learning();

#endif  // CHIAKEY_IBUS_ENGINE_H_
