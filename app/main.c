// Chiaki for Wii U: PlayStation Remote Play client (local network only). Starts the console's services and runs
// the frame loop; what the app does is in app.c.
#include "app.h"

#include "gpu.h"
#include "texto.h"

#include <coreinit/thread.h>
#include <coreinit/time.h>

static uint64_t now_ms(void)
{
  return (uint64_t) OSTicksToMilliseconds(OSGetTime());
}

int main(int argc, char **argv)
{
  (void) argc; (void) argv;

  wiiu_proc_init();
  audio_init();
  log_early_init();
  log_install_crash_handler();
  app_log("Chiaki Wii U %s started", APP_VERSION);

  char info[160];
  bool gpu_ok = gpu_iniciar(info, sizeof(info)) == 0;
  app_log("%s", info);
  if (gpu_ok) {
    bool text_ok = texto_iniciar(info, sizeof(info)) == 0;
    app_log("%s%s", info, text_ok ? "" : " (no text will be shown)");
  }
  wiiu_net_init();
  wiiu_thread_priorities();
  input_init();
  app_start(now_ms());

  while (wiiu_proc_running()) {
    if (!wiiu_proc_in_foreground() || !gpu_ok) {
      OSSleepTicks(OSMillisecondsToTicks(16));
      continue;
    }
    gpu_cuadro_empezar();  // waits until the last frame is on screen, so what is read next is as fresh as possible
    uint64_t now = now_ms();
    input_read();
    app_step(now);
    texto_cuadro();
    for (int drc = 0; drc < 2; drc++) {
      gpu_pantalla_empezar(drc, app_background());
      app_draw(now);
      gpu_pantalla_terminar(drc);
    }
    gpu_cuadro_terminar();
  }

  app_log("shutting down");
  app_stop();
  texto_terminar();
  gpu_terminar();
  audio_fini();
  wiiu_net_shutdown();
  log_fini();
  wiiu_proc_shutdown();
  return 0;
}
