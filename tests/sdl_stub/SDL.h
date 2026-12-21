/* Declarations-only SDL2 stand-in so runtime/main_sdl.c can be syntax-checked where SDL2 is not installed
 * (make check-sdl-syntax). It is NOT a working SDL: nothing here is linked or run. */
#ifndef SDL_STUB_H
#define SDL_STUB_H
#include <stdint.h>
#include <stddef.h>
typedef uint8_t Uint8; typedef uint32_t Uint32; typedef uint64_t Uint64; typedef int32_t Sint32; typedef int16_t Sint16;
typedef struct SDL_Window SDL_Window; typedef struct SDL_Renderer SDL_Renderer; typedef struct SDL_Texture SDL_Texture; typedef struct SDL_GameController SDL_GameController;
typedef Uint32 SDL_AudioDeviceID; typedef Sint32 SDL_Keycode; typedef struct { int x, y, w, h; } SDL_Rect;
typedef struct { int freq; uint16_t format; Uint8 channels; uint16_t samples; void (*callback)(void *, Uint8 *, int); void *userdata; } SDL_AudioSpec;
typedef struct { Uint32 type; struct { int repeat; struct { SDL_Keycode sym; int scancode; } keysym; } key; struct { char *file; } drop; struct { Uint8 button; } cbutton; struct { Uint8 axis; Sint16 value; } caxis; struct { Sint32 which; } cdevice; } SDL_Event;
enum { SDL_QUIT = 0x100, SDL_KEYDOWN = 0x300, SDL_DROPFILE = 0x1000, SDL_CONTROLLERAXISMOTION = 0x650 - 1, SDL_CONTROLLERBUTTONDOWN = 0x650, SDL_CONTROLLERDEVICEADDED = 0x653 };
enum { SDL_INIT_VIDEO = 0x20, SDL_INIT_AUDIO = 0x10, SDL_INIT_GAMECONTROLLER = 0x2000 };
enum { SDL_WINDOWPOS_CENTERED = 0x2FFF0000, SDL_WINDOW_RESIZABLE = 0x20, SDL_WINDOW_FULLSCREEN_DESKTOP = 0x1001 };
enum { SDL_RENDERER_ACCELERATED = 2, SDL_RENDERER_PRESENTVSYNC = 4, SDL_PIXELFORMAT_ARGB8888 = 0x16362004, SDL_TEXTUREACCESS_STREAMING = 1 };
enum { AUDIO_S16SYS = 0x8010 };
enum { SDLK_RETURN = 13, SDLK_ESCAPE = 27, SDLK_SPACE = 32, SDLK_c = 'c', SDLK_x = 'x', SDLK_z = 'z', SDLK_DELETE = 127, SDLK_F1 = 0x4000003A, SDLK_F2, SDLK_F5 = 0x4000003E, SDLK_F11 = 0x40000044, SDLK_RIGHT = 0x4000004F, SDLK_LEFT, SDLK_DOWN, SDLK_UP, SDLK_KP_ENTER = 0x40000058 };
enum { SDL_SCANCODE_ESCAPE = 41 };
typedef int SDL_Scancode; const char *SDL_GetScancodeName(SDL_Scancode);
enum { SDL_SCANCODE_A = 4, SDL_SCANCODE_S = 22, SDL_SCANCODE_X = 27, SDL_SCANCODE_Z = 29, SDL_SCANCODE_RETURN = 40, SDL_SCANCODE_BACKSPACE = 42, SDL_SCANCODE_SPACE = 44, SDL_SCANCODE_RIGHT = 79, SDL_SCANCODE_LEFT, SDL_SCANCODE_DOWN, SDL_SCANCODE_UP, SDL_SCANCODE_RSHIFT = 229 };
enum { SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_Y, SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_GUIDE, SDL_CONTROLLER_BUTTON_START,
       SDL_CONTROLLER_BUTTON_LEFTSTICK, SDL_CONTROLLER_BUTTON_RIGHTSTICK, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN, SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT };
enum { SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY, SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_AXIS_RIGHTY, SDL_CONTROLLER_AXIS_TRIGGERLEFT, SDL_CONTROLLER_AXIS_TRIGGERRIGHT };
typedef int SDL_GameControllerButton; typedef int SDL_GameControllerAxis;
#define SDL_HINT_RENDER_SCALE_QUALITY "SDL_RENDER_SCALE_QUALITY"
#define SDL_zero(x) memset(&(x), 0, sizeof(x))
int SDL_Init(Uint32); void SDL_Quit(void); const char *SDL_GetError(void); char *SDL_GetBasePath(void); void SDL_free(void *); void SDL_Delay(Uint32);
SDL_Window *SDL_CreateWindow(const char *, int, int, int, int, Uint32); void SDL_DestroyWindow(SDL_Window *); int SDL_SetWindowFullscreen(SDL_Window *, Uint32);
SDL_Renderer *SDL_CreateRenderer(SDL_Window *, int, Uint32); void SDL_DestroyRenderer(SDL_Renderer *); int SDL_RenderSetLogicalSize(SDL_Renderer *, int, int); int SDL_RenderSetVSync(SDL_Renderer *, int);
SDL_Texture *SDL_CreateTexture(SDL_Renderer *, Uint32, int, int, int); void SDL_DestroyTexture(SDL_Texture *); int SDL_UpdateTexture(SDL_Texture *, const SDL_Rect *, const void *, int);
int SDL_RenderClear(SDL_Renderer *); int SDL_RenderCopy(SDL_Renderer *, SDL_Texture *, const SDL_Rect *, const SDL_Rect *); void SDL_RenderPresent(SDL_Renderer *); int SDL_SetHint(const char *, const char *);
int SDL_PollEvent(SDL_Event *); const Uint8 *SDL_GetKeyboardState(int *); Uint64 SDL_GetPerformanceCounter(void); Uint64 SDL_GetPerformanceFrequency(void);
int SDL_NumJoysticks(void); int SDL_IsGameController(int); SDL_GameController *SDL_GameControllerOpen(int); void SDL_GameControllerClose(SDL_GameController *);
Uint8 SDL_GameControllerGetButton(SDL_GameController *, int); Sint16 SDL_GameControllerGetAxis(SDL_GameController *, int);
SDL_AudioDeviceID SDL_OpenAudioDevice(const char *, int, const SDL_AudioSpec *, SDL_AudioSpec *, int); void SDL_PauseAudioDevice(SDL_AudioDeviceID, int); void SDL_CloseAudioDevice(SDL_AudioDeviceID);
void SDL_LockAudioDevice(SDL_AudioDeviceID); void SDL_UnlockAudioDevice(SDL_AudioDeviceID);
#endif
