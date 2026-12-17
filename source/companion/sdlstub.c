/* Link-time stand-in for libSDL2-2.0.so.0: the real library on the device is used at run time. */
#define F(n) void n(void) {}
F(SDL_Init) F(SDL_Quit) F(SDL_SetHint) F(SDL_GetError) F(SDL_CreateWindow) F(SDL_CreateRenderer) F(SDL_CreateTexture)
F(SDL_DestroyTexture) F(SDL_UpdateTexture) F(SDL_RenderClear) F(SDL_RenderCopy) F(SDL_RenderPresent) F(SDL_WaitEventTimeout)
F(SDL_PollEvent) F(SDL_GetWindowSize) F(SDL_GetRendererOutputSize)
