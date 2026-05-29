#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>

#include "acyacsl.h"

#define GOOEY_IMPLEMENTATION
#include "gooey.h"

/* @todo sandbox this */
#include "stb_truetype.h"
#define NPFONT_IMPLEMENTATION
#include "npfont.h"
#define NPUNICODE_IMPLEMENTATION
#include "npunicode.h"

#define BACKGROUND_COLOR 0x20101aff
#define PELLET_COLOR     0xffffffff
#define BALL_COLOR       0xffffffff
#define TEXT_COLOT       0xffffffff

#define PIX_DIV 4

#define AREA_WIDTH 800 * PIX_DIV
#define AREA_HEIGHT 600 * PIX_DIV

#define PELLET_WIDTH  (AREA_WIDTH * 1 / 22)
#define PELLET_HEIGHT (AREA_HEIGHT * 1 / 5)

#define BALL_WIDTH  (AREA_WIDTH * 1 / 22)
#define BALL_HEIGHT BALL_WIDTH

typedef struct {
	Rect_I32 rect;
	Vec2_I32 velocity;
	Bool isControlledByComputer;
} Pellet;

typedef struct {
	Rect_I32 rect;
	Vec2_I32 velocity;
} Ball;

typedef struct {
	Pellet pellets[2];
	Ball ball;
	I32 inputs[2];
} Game;

Bool rectsCollide(Rect_I32 a, Rect_I32 b) {
	return a.x < b.x + b.w && a.x + a.w > b.x && a.y < b.y + b.h && a.y + a.h > b.y;
}

Void gameUpdate(Game *game) {
	I32 middleP = game->pellets[1].rect.y + game->pellets[1].rect.w / 2;
	I32 middleB = game->ball.rect.y + game->ball.rect.w / 2;
	I32 dist = middleB - middleP;
	printf("dist:  %d\n", dist);
	if (dist < 0) {
		printf("here 1\n");
		game->inputs[1] = -1;
	}
	if (dist > 0) {
		printf("here 2\n");
		game->inputs[1] = 1;
	}

	for (Int i = 0; i < 2; i++) {
		if (game->inputs[i] == -1) {
			game->pellets[i].velocity.y -= 8;
		} else if (game->inputs[i] == 1) {
			game->pellets[i].velocity.y += 8;
		}
		game->pellets[i].velocity.y =
			MAX(0, ABS(game->pellets[i].velocity.y) - 1) * SIGN(game->pellets[i].velocity.y);

		game->pellets[i].velocity.y = CLAMP(
			game->pellets[i].velocity.y,
			-28,
			28
		);
	}

	game->ball.rect.x += game->ball.velocity.x;
	game->ball.rect.y += game->ball.velocity.y;
	game->ball.rect.y = CLAMP(
		game->ball.rect.y,
		0,
		AREA_HEIGHT - game->ball.rect.h
	);
	if (game->ball.rect.y == 0 || game->ball.rect.y == AREA_HEIGHT - game->ball.rect.h) {
		game->ball.velocity.y *= -1;
	}

	for (Int i = 0; i < 2; i++) {
		game->pellets[i].rect.x += game->pellets[i].velocity.x;
		game->pellets[i].rect.y += game->pellets[i].velocity.y;

		game->pellets[i].rect.y = CLAMP(
			game->pellets[i].rect.y,
			0,
			AREA_HEIGHT - game->pellets[i].rect.h
		);
	}

	if (game->ball.velocity.x < 0 && rectsCollide(game->pellets[0].rect, game->ball.rect)) {
		game->ball.velocity.x *= -1;
	}
	if (game->ball.velocity.x > 0 && rectsCollide(game->pellets[1].rect, game->ball.rect)) {
		game->ball.velocity.x *= -1;
	}
}

Void gameRender(Game *game, gooey_Ctx *gctx) {
	gooey_setDrawColor(gctx, BACKGROUND_COLOR);
	gooey_clear(gctx);

	for (Int i = 0; i < 2; i++) {
		gooey_setDrawColor(gctx, PELLET_COLOR);
		gooey_fillRect(
			gctx,
			make_Rect_I32(
				game->pellets[i].rect.x / PIX_DIV,
				game->pellets[i].rect.y / PIX_DIV,
				game->pellets[i].rect.w / PIX_DIV,
				game->pellets[i].rect.h / PIX_DIV
			)
		);
	}
	gooey_fillRect(
		gctx,
		make_Rect_I32(
			game->ball.rect.x / PIX_DIV,
			game->ball.rect.y / PIX_DIV,
			game->ball.rect.w / PIX_DIV,
			game->ball.rect.h / PIX_DIV
		)
	);
}

Int main(Int argc, Char **argv) {
	UNUSED(argc);
	UNUSED(argv);

	gooey_Ctx gctx = {0};
	gooey_Cfg cfg = {0};

	cfg.w = 800;
	cfg.h = 600;
	cfg.name = "«saevite window title»";

	gooey_init(&gctx, &cfg);

	//Allocator npfontAllocator = {malloc, free};

	//U32 fontIndex = 0;
	//U32 fsIndex = 0;

	//npfont_init(&&fctx, &npfontAllocator);
	//npfont_setGooeyContext(&fctx, &gctx);

	//fontIndex = npfont_loadFont(&fctx, "monospace.ttf");
	//npfont_fontStackNew(&fctx, &fsIndex);
	//npfont_fontStackSelect(&fctx, fsIndex);
	//npfont_pushFont(
	//	&fctx,
	//	fontIndex,
	//	npfont_sizeFromPoints(&fctx, fontIndex, 30)
	//);

	Game game = {0};
	game.pellets[0].rect = make_Rect_I32(0, 0, PELLET_WIDTH, PELLET_HEIGHT);
	game.pellets[1].rect = make_Rect_I32(AREA_WIDTH - PELLET_WIDTH, 0, PELLET_WIDTH, PELLET_HEIGHT);
	game.ball.rect = make_Rect_I32(
		AREA_WIDTH / 2 - BALL_WIDTH / 2,
		AREA_HEIGHT / 2 - BALL_HEIGHT / 2,
		BALL_WIDTH,
		BALL_HEIGHT
	);
	game.ball.velocity.x = -12;
	game.ball.velocity.y = -12;

	U64 tick_begin = 0;
	U64 tick_end = 0;

	gooey_Event gev = {0};

	while (!gooey_windowShouldClose(&gctx)) {
		tick_begin = gooey_getNs(&gctx);

		while (gooey_pollEvent(&gctx, &gev)) {
			Bool isUp = gooey_event_key_isUp(&gctx, &gev);
			Bool isDown = gooey_event_key_isDown(&gctx, &gev);
			if (isUp || isDown) {
				U64 key = 0;
				gooey_event_key_getKey(&gctx, &gev, &key);

				/**/ if (key == 'w' && isUp   && game.inputs[0] == -1) {game.inputs[0] = 0;}
				else if (key == 'w' && isDown                        ) {game.inputs[0] = -1;}
				else if (key == 's' && isUp   && game.inputs[0] ==  1) {game.inputs[0] = 0;}
				else if (key == 's' && isDown                        ) {game.inputs[0] = 1;}
				else if (key == 'u' && isUp   && game.inputs[1] != -1) {game.inputs[1] = 0;}
				else if (key == 'u' && isDown                        ) {game.inputs[1] = -1;}
				else if (key == 'j' && isUp   && game.inputs[1] !=  1) {game.inputs[1] = 0;}
				else if (key == 'j' && isDown                        ) {game.inputs[1] = 1;}
			}
		}

		gameUpdate(&game);

		gameRender(&game, &gctx);
		gooey_present(&gctx);

		tick_end = gooey_getNs(&gctx);
		if ((tick_end - tick_begin) < (1000000000.0 / 60.0)) {
			gooey_delayNs(&gctx, (1000000000.0 / 60.0) - (tick_end - tick_begin));
		}
		printf("frame: %fms\n", (tick_end - tick_begin) / 1000000.0);
	}
	gooey_exit(&gctx);
	
	return 0;
}
