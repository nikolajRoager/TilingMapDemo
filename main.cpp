#include <cmath>
#include <iostream>
#include <vector>
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_mixer.h>
#include <filesystem>
#include <future>

#include "texwrap.h"


namespace fs = std::filesystem;

#include "tile.h"

int main() {


    //The window we'll be rendering to
    SDL_Window* window=nullptr;
    //The window renderer
    SDL_Renderer* renderer=nullptr;
    TTF_Font* font=nullptr;

    if( SDL_Init( SDL_INIT_VIDEO | SDL_INIT_AUDIO ) < 0 )
    {
        std::cout<<( "SDL_Init Error: " + std::string( SDL_GetError() ) )<<std::endl;
        return 1;
    }

    SDL_SetHint( SDL_HINT_RENDER_SCALE_QUALITY, "1" );

    SDL_DisplayMode DM;
    SDL_GetCurrentDisplayMode(0, &DM);
    int windowWidthPx = DM.w;
    int windowHeightPx = DM.h;
    int mouseXPos=0, mouseYPos=0;

    //Everything in here is setup
    {
        window = SDL_CreateWindow( "I can write whatever I want here, and nobody can stop me! HA HA HA", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, windowWidthPx, windowHeightPx, SDL_WINDOW_SHOWN | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_RESIZABLE);
        if( window == nullptr) {
            std::cout<<( "Window could not be created! SDL Error:" + std::string( SDL_GetError() ) )<<std::endl;
            return 1;
        }
        //Create vsynced renderer for window
        renderer = SDL_CreateRenderer( window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC );
        if( renderer == nullptr)
        {
            std::cout<<( "Renderer could not be created! SDL Error: "+ std::string(SDL_GetError()) )<<std::endl;
            return 1;
        }

        //Initialize renderer color
        SDL_SetRenderDrawColor( renderer, 0xFF, 0xFF, 0xFF, 0xFF );

        //Initialize PNG loading
        int imgFlags = IMG_INIT_PNG | IMG_INIT_JPG;
        if( !( IMG_Init( imgFlags ) & imgFlags ) )
        {
            std::cout<<( "SDL_image could not initialize! SDL Error:" + std::string( SDL_GetError() ) )<<std::endl;
            return 1;
        }

        if( Mix_OpenAudio( 44100, MIX_DEFAULT_FORMAT, 2, 2048 ) < 0 ) {
            std::cout<<( "SDL_mixer could not initialize! SDL Error:" + std::string( Mix_GetError() ) )<<std::endl;
            return 1;
        }


        if (TTF_Init()==-1) {
            std::cout<<( "SDL_TTF could not initialize! SDL Error:" + std::string( SDL_GetError() ) )<<std::endl;
            return 1;
        }

        fs::path path = fs::path("assets")/"Montserrat-Regular.ttf";
        font=TTF_OpenFont( path.string().c_str(), 24 );
        if (font==nullptr) {
            std::cout<<("Failed to load font Montserrat-Regular.ttf, error "+std::string(TTF_GetError())+"")<<std::endl;
            return 1;
        }

        SDL_GetMouseState( &mouseXPos, &mouseYPos );
    }//End of setup


    std::vector<tile> tiles;

    //Each tile is 512x512 pixels
    int tileSize = 512;
    //My true grid width is 32 For a total of 16384x16384 pixels, let us use a less extreme example for testing
    int gridWidth=32;
    double scaleExponent=0.0;
    double maxScaleExponent=0.0;
    double minScaleExponent=-6.0;//Must be so gridWidth=(2^(-minScaleExponent-1))


    std::vector<std::future<tile>> futures;

    std::atomic<int> loadedTiles = 0;



    std::cout<<"Loading"<<std::endl;
    int zoomLvl=0;
    //Set up functions for asynchronously loading pngs
    for (int n = 1; n <= gridWidth; n*=2) {
        for (int x = 0; x < gridWidth/n; x++)
            for (int y = 0; y < gridWidth/n; y++)
                futures.push_back( std::async(std::launch::async, [=, &loadedTiles] {
                    try {
                        std::string fileName = "tile_"+std::to_string(zoomLvl)+"_"+std::to_string(y)+"_"+std::to_string(x)+".png";
                        tile t =tile(fileName,tileSize*x*n, tileSize*y*n, tileSize*n, tileSize*n,1.0/(2*n) ,1.0/n );
                        ++loadedTiles;
                        return t;
                    }
                    catch( std::exception& e ) {
                        ++loadedTiles;//Not really true, but needed so the loading bar finishes
                        throw;
                    }
                }));
        zoomLvl++;
    }

    //Display a loading bar
    int totalTiles = futures.size();
    while (loadedTiles < totalTiles) {

        SDL_SetRenderDrawColor(renderer, 0x00, 0x00, 0x00, 0x00);
        SDL_RenderClear( renderer );

        SDL_Rect loadingBarRect = { 0, windowHeightPx/2, (windowWidthPx*loadedTiles)/totalTiles,  windowHeightPx/4};
        SDL_SetRenderDrawColor(renderer, 0x00, 0xFF, 0x00, 0xFF);
        SDL_RenderFillRect( renderer, &loadingBarRect );

        SDL_RenderPresent( renderer );
    }

    //Collect the loaded tiles
    for (auto& future : futures)
            try {
                tiles.push_back(future.get());
            }
            catch (std::exception& e) {
                std::cout << e.what() << std::endl;
                tiles.clear();
                //Delete everything
                {
                    SDL_DestroyRenderer(renderer);
                    SDL_DestroyWindow(window);
                    TTF_CloseFont(font);
                    TTF_Quit();
                    IMG_Quit();
                    SDL_Quit();
                }
                return 1;
            }

    std::cout<<"Loaded"<<std::endl;
    double screenMinX=0, screenMinY=0;
    double scale=1.0;

    uint32_t pmillis=SDL_GetTicks();
    bool quit = false;
    bool leftPressed=false;
    bool rightPressed=false;
    bool upPressed=false;
    bool downPressed=false;
    bool zoomInPressed=false;
    bool zoomOutPressed=false;

    int nReadyTiles=0;
    texwrap readyTilesCounter("Ready tiles=0",renderer,font,255,0,0);

    while (!quit) {
        unsigned int millis = SDL_GetTicks();
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                quit = true;
            }
            if (event.type == SDL_WINDOWEVENT) {
                switch( event.window.event ) {
                    case SDL_WINDOWEVENT_SIZE_CHANGED:
                        windowWidthPx = event.window.data1;
                        windowHeightPx = event.window.data2;
                        break;
                    default:
                        break;
                }
            }
            if (event.type == SDL_KEYDOWN) {
                if (event.key.keysym.sym == SDLK_LEFT) {
                    leftPressed=true;
                }
                if (event.key.keysym.sym == SDLK_RIGHT) {
                    rightPressed=true;
                }
                if (event.key.keysym.sym == SDLK_UP) {
                    upPressed=true;
                }
                if (event.key.keysym.sym == SDLK_DOWN) {
                    downPressed=true;
                }
                if (event.key.keysym.sym == SDLK_z) {
                    zoomInPressed=true;
                }
                if (event.key.keysym.sym == SDLK_x) {
                    zoomOutPressed=true;
                }
            }
            if (event.type == SDL_KEYUP) {
                if (event.key.keysym.sym == SDLK_LEFT) {
                    leftPressed=false;
                }
                if (event.key.keysym.sym == SDLK_RIGHT) {
                    rightPressed=false;
                }
                if (event.key.keysym.sym == SDLK_UP) {
                    upPressed=false;
                }
                if (event.key.keysym.sym == SDLK_DOWN) {
                    downPressed=false;
                }
                if (event.key.keysym.sym == SDLK_z) {
                    zoomInPressed=false;
                }
                if (event.key.keysym.sym == SDLK_x) {
                    zoomOutPressed=false;
                }
            }
        }

        if (leftPressed)
            screenMinX-=(millis-pmillis);
        if (rightPressed)
            screenMinX+=(millis-pmillis);
        if (upPressed)
            screenMinY-=(millis-pmillis);
        if (downPressed)
            screenMinY+=(millis-pmillis);
        if (zoomInPressed) {
            scaleExponent+=(millis-pmillis)*0.001;
            scaleExponent=scaleExponent>maxScaleExponent?maxScaleExponent:scaleExponent;
            scale = std::pow(2.0,scaleExponent);
        }
        if (zoomOutPressed) {
            scaleExponent-=(millis-pmillis)*0.001;
            scaleExponent=scaleExponent<minScaleExponent?minScaleExponent:scaleExponent;
            scale = std::pow(2.0,scaleExponent);
        }

        //Update which tiles are ready
        //Only update the displayed number of ready tiles if it changes
        int thisNReadyTiles=0;
        for (tile& tile : tiles) {
            tile.update(screenMinX,screenMinX+windowWidthPx,screenMinY,screenMinY+windowHeightPx,scale,renderer);
            thisNReadyTiles+= tile.isReady() ? 1 : 0;
        }
        if (thisNReadyTiles!=nReadyTiles) {
            nReadyTiles=thisNReadyTiles;
            readyTilesCounter=texwrap ("Ready tiles="+std::to_string(nReadyTiles),renderer,font,255,0,0);
        }


        SDL_SetRenderDrawColor(renderer, 0x00, 0x00, 0x00, 0x00);
        SDL_RenderClear( renderer );

        for (const tile& tile : tiles) {
            tile.draw(screenMinX,screenMinY,scale,renderer);
        }

        readyTilesCounter.render(0,0,renderer);

        SDL_RenderPresent( renderer );

        pmillis=millis;
    }

    std::cout<<"Freeing data"<<std::endl;
    //We need the tile destructor (unloads loaded textures) to be called before we delete the renderer
    tiles.clear();
    std::cout<<"Freeing renderer"<<std::endl;
    //Delete everything
    {
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        TTF_CloseFont(font);
        TTF_Quit();
        IMG_Quit();
        SDL_Quit();
    }
    return 0;
}
