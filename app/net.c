#include "app.h"

#include <stdlib.h>
#include <malloc.h>

#include <coreinit/thread.h>
#include <nn/nets2/somemopt.h>

#include <chiaki/thread.h>

// 0x300000 is the maximum for somemopt
#define NET_MEMORY_SIZE 0x300000

static OSThread memoryThread;

static int wiiu_net_memory_thread(int argc, void *argv)
{
  // This provides a bunch of memory to the net stack,
  // which we can use for buffering the videostream socket
  void* mem = memalign(0x40, NET_MEMORY_SIZE);
  // BIG_BUFFERS, and not leaving the main thread waiting if this fails: as GreenU does on the console
  int rc = mem ? somemopt(SOMEMOPT_REQUEST_INIT, mem, NET_MEMORY_SIZE, SOMEMOPT_FLAGS_BIG_BUFFERS) : -1;
  printf("SOMEMOPT_REQUEST_INIT: %d\n", rc);
  if (rc < 0)
    somemopt(SOMEMOPT_REQUEST_CANCEL_WAIT, NULL, 0, SOMEMOPT_FLAGS_NONE);

  return 0;
}

static void wiiu_net_thread_deallocator(OSThread* thread, void* stack)
{
  free(stack);
}

void wiiu_net_init(void)
{
  const int stack_size = 4 * 1024 * 1024;
  uint8_t* stack = (uint8_t*)memalign(16, stack_size);
  if (!stack) {
    return;
  }

  if (!OSCreateThread(&memoryThread,
                      wiiu_net_memory_thread,
                      0, NULL,
                      stack + stack_size, stack_size,
                      0x10,
                      OS_THREAD_ATTRIB_AFFINITY_ANY | OS_THREAD_ATTRIB_DETACHED))
  {
    free(stack);
    return;
  }

  OSSetThreadName(&memoryThread, "NetMemory");
  OSSetThreadDeallocator(&memoryThread, wiiu_net_thread_deallocator);
  OSResumeThread(&memoryThread);

  // wait for somemopt to be initialized
  int rc = somemopt(SOMEMOPT_REQUEST_WAIT_FOR_INIT, NULL, 0, SOMEMOPT_FLAGS_NONE);
  printf("SOMEMOPT_REQUEST_WAIT_FOR_INIT: %d\n", rc);
}

void wiiu_net_shutdown(void)
{
  // nothing here yet
}

// The main thread (menus, drawing, GamePad) has 16 and so had all of Chiaki's. Lower goes first.
static void thread_started(ChiakiThreadName name, void *user)
{
  (void) user;
  int priority = 14;
  if (name == CHIAKI_THREAD_NAME_TAKION)        // receives, decrypts and decodes: late here means packets lost
    priority = 11;
  else if (name == CHIAKI_THREAD_NAME_GKCRYPT)  // prepares the keys the one above needs
    priority = 12;
  OSSetThreadPriority(OSGetCurrentThread(), priority);
}

void wiiu_background_thread(void)
{
  OSSetThreadPriority(OSGetCurrentThread(), 20);
}

void wiiu_thread_priorities(void)
{
  chiaki_thread_set_affinity_cb(thread_started, NULL);
}
