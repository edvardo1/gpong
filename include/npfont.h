#if !defined(NPFONT_H)
#define NPFONT_H

#define npfont_NO_FONT    ((U32)0xffffffff)
#define npfont_NO_TEXTURE ((U16)0xffff)
//#define npfont_NO_SIZE (~(U32)0)

typedef struct npfont_Ctx npfont_Ctx;

typedef U32 npfont_FontIndex;
typedef float npfont_FontSize;

typedef struct npfont_Glyph npfont_Glyph;
typedef struct npfont_GlyphInfo npfont_GlyphInfo;

struct npfont_GlyphInfo {
	Rect_I32 src;
	Rect_I32 dst;
	I32 textureIndex;
	I32 xAdvance;
	I32 xOffset;
	I32 yOffset;
	I32 ascent;
	I32 descent;
	I32 lineGap;
	npfont_FontSize fontSize;
};

/* Q: why is this struct like this instead of just a U32
 * A: to support multiple codepoint glyphs in the future :) */
struct npfont_Glyph {
	U32 *codepoints;
	U32 len;
};

Void npfont_init(npfont_Ctx **ctxPtr, Allocator *allocator);
Void npfont_deinit(npfont_Ctx *ctx);

npfont_FontSize npfont_sizeFromPoints(
	npfont_Ctx *ctx,
	const npfont_FontIndex fontIndex,
	const I32 points
);
Void npfont_setGooeyContext(npfont_Ctx *ctx, gooey_Ctx *gctx);

npfont_FontIndex npfont_loadFont(npfont_Ctx *ctx, const char *filepath);
Int npfont_freeFont(npfont_Ctx *ctx, npfont_FontIndex index);

Void npfont_pushFont(npfont_Ctx *ctx, npfont_FontIndex index, npfont_FontSize size);
Void npfont_popFont(npfont_Ctx *ctx, npfont_FontIndex *index, npfont_FontSize *size);
Void npfont_peekFont(npfont_Ctx *ctx, npfont_FontIndex *index, npfont_FontSize *size);
Int npfont_fontStackNew(npfont_Ctx *ctx, U32 *index);
Int npfont_fontStackSelect(npfont_Ctx *ctx, U32 index);

Void npfont_loadGlyphs(npfont_Ctx *ctx, npfont_Glyph *glyphs, U32 glyphsLen);
Int npfont_getGlyphInfo(
	npfont_Ctx *ctx,
	U32 *codepoints,
	U32 codepointsLen,
	npfont_GlyphInfo *glyphInfo
);

#endif /* !defined(NPFONT_H) */

#if defined(NPFONT_IMPLEMENTATION)

typedef struct npfont_MapKey npfont_MapKey;
typedef struct npfont_MapValue npfont_MapValue;
typedef struct npfont__FontStack npfont__FontStack;

static_assert(sizeof(npfont_FontIndex) == 4);

struct npfont_MapKey {
	npfont_Glyph glyph;
	npfont_FontIndex fontIndex;
	npfont_FontSize fontSize;
};

struct npfont_MapValue {
	Rect_I32 src;

	I32 xOffset;
	I32 yOffset;
	I32 xAdvance;

	U32 textureIndex;
	U16 width;
	U16 height;
};

#define FONT_STACK_CAPACITY 32

struct npfont__FontStack {
	struct {
		npfont_FontSize  size;
		npfont_FontIndex index;
	} stack[FONT_STACK_CAPACITY];
	I32 top;
};

struct npfont_Ctx {
	npfont_MapKey *mapKeys;
	npfont_MapValue *mapValues;
	U32 mapLen;
	U32 mapCount;

	DynamicArray(npfont__FontStack) fontStacks;
	U32 selected_fontstack;

	//npfont_FontSize currentSize;
	//npfont_FontIndex currentFontIndex;
	/*String8 currentText;*/
	/*Rect_I32 lastDimensions;*/

	/* maybe try keeping the bitmaps as well */
	genDa(gooey_Texture) textures;
	genDa(U32) freeTextures;
	Allocator allocator;
	Arena codepointsArena;
	Arena pixelsArena;

	gooey_Ctx *gctx;

	/* sbtt stuff */
	genDa(stbtt_fontinfo) fonts;
	genDa(U8 *) fontFiles;
};

U32 npfont__hashKey(const npfont_MapKey *key);
Void npfont__growMap(npfont_Ctx *ctx);
Bool npfont__isTextureIndexFree(npfont_Ctx *ctx, U32 textureIndex);
Void npfont__freeTextureIndex(npfont_Ctx *ctx, U32 textureIndex);
Void npfont__occupyTextureIndex(npfont_Ctx *ctx, U32 textureIndex);
U32 npfont__getTextureIndex(npfont_Ctx *ctx);
Bool npfont__glyph_eq(const npfont_Glyph *a, const npfont_Glyph *b);
Void npfont__mapOccupyIndex(npfont_Ctx *ctx, U32 index, const npfont_Glyph *glyph);
U32 npfont__mapIndexFromGlyph(npfont_Ctx *ctx, npfont_Glyph *glyph, Bool *isFree);
Void npfont__loadSingleGlyph(npfont_Ctx *ctx, npfont_Glyph *glyph);

U32 npfont__hashKey(const npfont_MapKey *key) {
	union {npfont_FontSize fs; U32 u;} fi;
	fi.fs = key->fontSize;
	return 
		djb2(key->glyph.codepoints, key->glyph.len * sizeof(U32)) ^
		key->fontIndex  ^
		fi.u;
}

Void npfont__growMap(npfont_Ctx *ctx) {
	npfont_MapKey *oldKeys = ctx->mapKeys;
	npfont_MapValue *oldValues = ctx->mapValues;
	npfont_MapKey *newKeys = NULL;
	npfont_MapValue *newValues = NULL;

	const U32 oldLen = ctx->mapLen;
	U32 newLen = 0;
	if (oldLen == 0) {
		newLen = 256;
	} else {
		newLen = oldLen << 1;
	}

	newKeys = ctx->allocator.alloc(newLen * sizeof(*newKeys));
	assert(newKeys != NULL);
	memZero(newKeys, newLen * sizeof(*newKeys));

	newValues = ctx->allocator.alloc(newLen * sizeof(*newValues));
	assert(newValues != NULL);
	memZero(newValues, newLen * sizeof(*newValues));

	for (Uint mapIndex = 0; mapIndex < newLen; mapIndex++) {
		memZero(&newKeys[mapIndex], sizeof(newKeys[mapIndex]));
		memZero(&newValues[mapIndex], sizeof(newValues[mapIndex]));

		newKeys[mapIndex].fontIndex = npfont_NO_FONT;
		newValues[mapIndex].textureIndex = npfont_NO_TEXTURE;
	}

	for (U32 mapIndex = 0; mapIndex < oldLen; mapIndex++) {
		const npfont_MapKey *key = &oldKeys[mapIndex];
		const Bool isFree = key->fontIndex == npfont_NO_FONT;
		if (!isFree) {
			U32 newIndex = npfont__hashKey(key) % newLen;
			while (newKeys[newIndex].fontIndex != npfont_NO_FONT) {
				newIndex = (newIndex + 1) % newLen;
			}
			newKeys[newIndex] = *key;
			newValues[newIndex] = oldValues[mapIndex];
		}
	}

	ctx->mapLen = newLen;
	ctx->mapKeys = newKeys;
	ctx->mapValues = newValues;

	if (oldKeys != NULL) {
		ctx->allocator.free(oldKeys);
	}
	if (oldValues != NULL) {
		ctx->allocator.free(oldValues);
	}
}

Void npfont_init(npfont_Ctx **ctxPtr, Allocator *allocator) {
	Int err = 0;
	*ctxPtr = allocator->alloc(sizeof(npfont_Ctx));
	assert(*ctxPtr != NULL);

	npfont_Ctx *ctx = *ctxPtr;
	memZero(ctx, sizeof(*ctx));

	ctx->allocator = *allocator;
	err = arenaAlloc(&ctx->codepointsArena, KIBI, ctx->allocator);
	assert(!err);
	err = arenaAlloc(&ctx->pixelsArena,     KIBI, ctx->allocator);
	assert(!err);

	/* @todo */
	ctx->mapLen = 0;
	npfont__growMap(ctx);

	//ctx->mapLen = 1024;

	//ctx->mapKeys = allocator->alloc(ctx->mapLen * sizeof(*ctx->mapKeys));
	//memZero(ctx->mapKeys, ctx->mapLen * sizeof(*ctx->mapKeys));

	//ctx->mapValues = allocator->alloc(ctx->mapLen * sizeof(*ctx->mapValues));
	//memZero(ctx->mapValues, ctx->mapLen * sizeof(*ctx->mapValues));

	//for (Uint i = 0; i < ctx->mapLen; i++) {
	//	ctx->mapKeys[i].fontIndex = npfont_NO_FONT;
	//	ctx->mapValues[i].textureIndex = npfont_NO_TEXTURE;
	//}
}

Void npfont_deinit(npfont_Ctx *ctx) {
	Usize i = 0;

	ctx->allocator.free(ctx->mapKeys);
	ctx->allocator.free(ctx->mapValues);

	for (i = 0; i < ctx->fontFiles.len; i++) {
		ctx->allocator.free(ctx->fontFiles.items[i]);
	}

	ctx->allocator.free(ctx);
}

/* WTF IS THIS DOING HERE? */
int readWholeFile(const char *filename, U8 **buf, size_t *size) {
	FILE *fp = NULL;
	U8 *internalBuf = NULL;
	int err = 0;

	fp = fopen(filename, "rb");
	if (fp == NULL) {
		goto err;
	}

	err = fseek(fp, 0, SEEK_END);
	if (err) {
		goto err;
	}
	size_t ftellSize = ftell(fp);
	if (size != NULL) {
		*size = ftellSize;
	}

	err = fseek(fp, 0, SEEK_SET);
	if (err) {
		goto err;
	}

	if (buf != NULL) {
		internalBuf = malloc(sizeof(U8) * ftellSize);
		if (internalBuf == NULL) {
			goto err;
		}

		size_t freadSize = fread(internalBuf, 1, ftellSize, fp);
		if (freadSize != ftellSize) {
			goto err;
		}

		*buf = internalBuf;
	}

	fclose(fp);

	return 0;
err:
	if (fp != NULL) {
		fclose(fp);
	}
	if (internalBuf != NULL) {
		free(internalBuf);
	}

	return 1;
}

npfont_FontIndex npfont_loadFont(npfont_Ctx *ctx, const char *filepath) {
	U8 *ttfBuffer = NULL;
	Int err = readWholeFile(filepath, &ttfBuffer, NULL);
	if (err) {
		fprintf(stderr, "failed to read file \"%s\"\n", filepath);
		exit(1);
	}

	daAppendAZ(&ctx->fonts, ctx->allocator);

	Int success = stbtt_InitFont(
		&ctx->fonts.items[ctx->fonts.len - 1],
		ttfBuffer,
		stbtt_GetFontOffsetForIndex(ttfBuffer, 0)
	);
	assert(success);
	daAppendA(&ctx->fontFiles, ttfBuffer, ctx->allocator);

	return ctx->fonts.len - 1;
}

Bool npfont__isFontOnStack(npfont_Ctx *ctx, npfont_FontIndex index, npfont_FontSize size) {
	Int i = 0;
	assert(ctx->selected_fontstack < ctx->fontStacks.len);
	npfont__FontStack *fontStack = &ctx->fontStacks.items[ctx->selected_fontstack];

	for (i = 0; i < fontStack->top; i++) {
		if (fontStack->stack[i].index == index && fontStack->stack[i].size == size) {
			return true;
		}
	}
	return false;
}

Int npfont_freeFontOfSize(npfont_Ctx *ctx, npfont_FontIndex index, npfont_FontSize size) {
	U32 mapIndex = 0;
	npfont_MapKey *key = NULL;
	npfont_MapValue *value = NULL;

	assert(!npfont__isFontOnStack(ctx, index, size));
	
	for (mapIndex = 0; mapIndex < ctx->mapLen; mapIndex++) {
		key = &ctx->mapKeys[mapIndex];
		value = &ctx->mapValues[mapIndex];

		if (key->fontIndex == index && key->fontSize == size) {
			key->fontIndex = npfont_NO_FONT;
			gooey_freeTexture(ctx->gctx, &ctx->textures.items[value->textureIndex]);
			npfont__freeTextureIndex(ctx, value->textureIndex);
		}
	}

	return 0;
}

Void npfont_pushFont(npfont_Ctx *ctx, npfont_FontIndex index, npfont_FontSize size) {
	assert(ctx->selected_fontstack < ctx->fontStacks.len);
	npfont__FontStack *fontStack = &ctx->fontStacks.items[ctx->selected_fontstack];

	fontStack->stack[fontStack->top].index = index;
	fontStack->stack[fontStack->top].size = size;
	fontStack->top += 1;
	assert(fontStack->top < FONT_STACK_CAPACITY);
}

Void npfont_popFont(npfont_Ctx *ctx, npfont_FontIndex *index, npfont_FontSize *size) {
	assert(ctx->selected_fontstack < ctx->fontStacks.len);
	npfont__FontStack *fontStack = &ctx->fontStacks.items[ctx->selected_fontstack];

	assert(fontStack->top > 0);
	fontStack->top -= 1;

	if (index != NULL) {
		*index = fontStack->stack[fontStack->top].index;
	}

	if (size != NULL) {
		*size = fontStack->stack[fontStack->top].size;
	}
}

Void npfont_peekFont(npfont_Ctx *ctx, npfont_FontIndex *index, npfont_FontSize *size) {
	assert(ctx->selected_fontstack < ctx->fontStacks.len);
	npfont__FontStack *fontStack = &ctx->fontStacks.items[ctx->selected_fontstack];
	assert(fontStack->top > 0);

	if (index != NULL) {
		*index = fontStack->stack[fontStack->top - 1].index;
	}

	if (size != NULL) {
		*size = fontStack->stack[fontStack->top - 1].size;
	}
}

Int npfont_fontStackNew(npfont_Ctx *ctx, U32 *index) {
	daAppendAZ(&ctx->fontStacks, ctx->allocator);
	if (index != NULL) {
		*index = ctx->fontStacks.len - 1;
	}
	return 0;
}

Int npfont_fontStackSelect(npfont_Ctx *ctx, U32 index) {
	assert(index < ctx->fontStacks.len);
	ctx->selected_fontstack = index;
	return 0;
}

npfont_FontSize npfont_sizeFromPoints(
	npfont_Ctx *ctx,
	const npfont_FontIndex fontIndex,
	const I32 points
) {
	const I32 heightInPixels = points * 4 / 3;
	return stbtt_ScaleForPixelHeight(
		&ctx->fonts.items[fontIndex],
		heightInPixels
	);
}

Void npfont_setGooeyContext(npfont_Ctx *ctx, gooey_Ctx *gctx) {
	ctx->gctx = gctx;
}

Bool npfont__glyph_eq(const npfont_Glyph *a, const npfont_Glyph *b) {
	return
		a->len == b->len &&
		memcmp(a->codepoints, b->codepoints, a->len * sizeof(U32)) == 0;
}

Void npfont__mapOccupyIndex(npfont_Ctx *ctx, U32 index, const npfont_Glyph *glyph) {
	Int err = 0;
	assert(ctx->selected_fontstack < ctx->fontStacks.len);
	npfont__FontStack *fontStack = &ctx->fontStacks.items[ctx->selected_fontstack];
	const npfont_FontIndex fontIndex = fontStack->stack[fontStack->top - 1].index;
	const npfont_FontSize  fontSize  = fontStack->stack[fontStack->top - 1].size;
	npfont_MapKey *key = &ctx->mapKeys[index];

	key->fontIndex = fontIndex;
	key->fontSize = fontSize;
	key->glyph.len = glyph->len;

	key->glyph.codepoints = arenaPushArray(&ctx->codepointsArena, U32, glyph->len);
	if (key->glyph.codepoints == NULL) {
		err = arenaAlloc(
			&ctx->codepointsArena,
			ctx->codepointsArena.size << 2,
			ctx->allocator
		);
		assert(!err);

		key->glyph.codepoints = arenaPushArray(&ctx->codepointsArena, U32, glyph->len);
		assert(key->glyph.codepoints != NULL);
	}

	memCopy(key->glyph.codepoints, glyph->codepoints, glyph->len * sizeof(U32));
	ctx->mapCount++;
}

/*
 * @todo
 * this function seems extremely slow
 * it doesn't really matter since we're not getting a lot of glyphs in saevite but
 * it might be a good idea to look into optimizing it.
 */
U32 npfont__mapIndexFromGlyph(npfont_Ctx *ctx, npfont_Glyph *glyph, Bool *isFree) {
	if (ctx->mapCount * 2 >= ctx->mapLen) {
		npfont__growMap(ctx);
	}

	assert(ctx->selected_fontstack < ctx->fontStacks.len);
	npfont__FontStack *fontStack = &ctx->fontStacks.items[ctx->selected_fontstack];

	Bool keyIsEqual = false;
	const U32 maxIterations = ctx->mapLen - 1;
	const npfont_FontIndex fontIndex = fontStack->stack[fontStack->top - 1].index;
	const npfont_FontSize  fontSize  = fontStack->stack[fontStack->top - 1].size;
	npfont_MapKey key = {0};
	key.glyph = *glyph;
	key.fontIndex = fontIndex;
	key.fontSize  = fontSize;

	U32 mapIndex = npfont__hashKey(&key) & (ctx->mapLen - 1);

	Bool vIsFree = false;

	if (glyph->len != 1) {
		/* @todo deal with multiple codepoints */
		assert(0 && "only len 1 allowed for now");
	}

	for (U32 iterations = 0; iterations < maxIterations; iterations += 1) {
		npfont_MapKey *iterKey = &ctx->mapKeys[mapIndex];

		vIsFree = iterKey->fontIndex == npfont_NO_FONT;
		keyIsEqual = 
				key.fontIndex == iterKey->fontIndex &&
				key.fontSize  == iterKey->fontSize &&
				npfont__glyph_eq(&key.glyph, &iterKey->glyph);

		if (vIsFree || keyIsEqual) {
			if (isFree != NULL) {
				*isFree = vIsFree;
			}

			return mapIndex;
		}

		mapIndex = (mapIndex + 1) & (ctx->mapLen - 1);
	}

	assert(0);
	return 1;
}

Bool npfont__isTextureIndexFree(npfont_Ctx *ctx, U32 textureIndex) {
	U32 freeTextureBits = ctx->freeTextures.items[textureIndex / 32];
	return !((freeTextureBits) & (1 << (textureIndex % 32)));
}

Void npfont__freeTextureIndex(npfont_Ctx *ctx, U32 textureIndex) {
	if (ctx->freeTextures.len != (ctx->textures.len + 32 - 1) / 32) {
		daAppendAZ(&ctx->freeTextures, ctx->allocator);
		assert(ctx->freeTextures.len == (ctx->textures.len + 32 - 1) / 32);
	}
	ctx->freeTextures.items[textureIndex / 32] &= (U32)~(1 << (textureIndex % 32));
}

Void npfont__occupyTextureIndex(npfont_Ctx *ctx, U32 textureIndex) {
	if (ctx->freeTextures.len != (ctx->textures.len + 32 - 1) / 32) {
		daAppendAZ(&ctx->freeTextures, ctx->allocator);
		assert(ctx->freeTextures.len == (ctx->textures.len + 32 - 1) / 32);
	}
	ctx->freeTextures.items[textureIndex / 32] |= (1 << (textureIndex % 32));
}

U32 npfont__getTextureIndex(npfont_Ctx *ctx) {
	U32 textureIndex = 0;

	assert(ctx->freeTextures.len == (ctx->textures.len + 32 - 1) / 32);
	for (textureIndex = 0; textureIndex < ctx->textures.len; textureIndex++) {
		if (npfont__isTextureIndexFree(ctx, textureIndex)) {
			return textureIndex;
		}
	}

	daAppendAZ(&ctx->textures, ctx->allocator);
	npfont__occupyTextureIndex(ctx, textureIndex);

	return textureIndex;
}

Void npfont__loadSingleGlyph(npfont_Ctx *ctx, npfont_Glyph *glyph) {
	Bool isFree = false;
	assert(ctx->selected_fontstack < ctx->fontStacks.len);
	npfont__FontStack *fontStack = &ctx->fontStacks.items[ctx->selected_fontstack];
	const npfont_FontIndex fontIndex = fontStack->stack[fontStack->top - 1].index;
	const npfont_FontSize  fontSize  = fontStack->stack[fontStack->top - 1].size;
	stbtt_fontinfo *fontinfo = NULL;

	assert(fontIndex != npfont_NO_FONT);
	fontinfo = &ctx->fonts.items[fontIndex];

	const U32 mapIndex = npfont__mapIndexFromGlyph(ctx, glyph, &isFree);
	if (!isFree) {
		printf("tried to load glyph that is already loaded\n");
		assert(0);
		return;
	}
	npfont__mapOccupyIndex(ctx, mapIndex, glyph);

	npfont_MapValue *mval = &ctx->mapValues[mapIndex];

	I32 pixelsWidth  = 0;
	I32 pixelsHeight = 0;
	U32 codepoint = glyph->codepoints[0];
	assert(glyph->len == 1);

	U8 *alphaBitmap = stbtt_GetCodepointBitmap(
		fontinfo,
		0, fontSize,
		codepoint,
		&pixelsWidth,
		&pixelsHeight,
		&mval->xOffset,
		&mval->yOffset
	);

	I32 lsb = 0;
	stbtt_GetCodepointHMetrics(fontinfo, codepoint, &mval->xAdvance, &lsb);
	mval->xAdvance *= fontSize;

	if (alphaBitmap != NULL) {
		const U16 textureIndex = npfont__getTextureIndex(ctx);
		mval->textureIndex = textureIndex;

		const U32 pixelsSize = pixelsWidth * pixelsHeight * sizeof(U32);
		if (ctx->pixelsArena.size < pixelsSize) {
			assert(
				arenaAlloc(
					&ctx->pixelsArena,
					pixelsSize,
					ctx->allocator
				) != 1
			);
		}

		U32 *pixels = arenaPushArray(
			&ctx->pixelsArena,
			U32,
			pixelsWidth * pixelsHeight
		);
		assert(pixels != NULL);
		for (
			I32 pixelsIndex = 0;
			pixelsIndex < pixelsWidth * pixelsHeight;
			pixelsIndex++
		) {
			pixels[pixelsIndex] = 0xffffff00 | (U32)(alphaBitmap[pixelsIndex]);
		}

		gooey_loadTexture(
			ctx->gctx,
			&ctx->textures.items[textureIndex],
			pixels,
			pixelsWidth,
			pixelsHeight
		);

		arenaReset(&ctx->pixelsArena);

		mval->src = rect_I32(0, 0, pixelsWidth, pixelsHeight);
		mval->width  = pixelsWidth;
		mval->height = pixelsHeight;
	} else {
		//fprintf(stderr, "no texture for codepoint %d\n", codepoint);
		mval->textureIndex = npfont_NO_TEXTURE;
	}
}

Void npfont_loadGlyphs(npfont_Ctx *ctx, npfont_Glyph *glyphs, U32 glyphsLen) {
	for (U32 glyphIndex = 0; glyphIndex < glyphsLen; glyphIndex++) {
		npfont__loadSingleGlyph(ctx, &glyphs[glyphIndex]);
	}
}

Int npfont_getFontSize(npfont_Ctx *ctx, I32 fontStackIndex, npfont_FontSize *fontSize) {
	assert(ctx->selected_fontstack < ctx->fontStacks.len);
	npfont__FontStack *fontStack = &ctx->fontStacks.items[ctx->selected_fontstack];
	const I32 absoluteFontStackIndex =
		(fontStackIndex < 0) ? fontStack->top + fontStackIndex : fontStackIndex;
	if (fontSize != NULL) {
		*fontSize = fontStack->stack[absoluteFontStackIndex].size;
	}
	return 0;
}

Int npfont_getAscent(npfont_Ctx *ctx, I32 fontStackIndex, I32 *ascent) {
	assert(ctx->selected_fontstack < ctx->fontStacks.len);
	npfont__FontStack *fontStack = &ctx->fontStacks.items[ctx->selected_fontstack];
	const I32 absoluteFontStackIndex =
		(fontStackIndex < 0) ? fontStack->top + fontStackIndex : fontStackIndex;
	const I32 fontIndex = fontStack->stack[absoluteFontStackIndex].index;
	stbtt_GetFontVMetrics(&ctx->fonts.items[fontIndex], ascent, NULL, NULL);
	return 0;
}

Int npfont_getDescent(npfont_Ctx *ctx, I32 fontStackIndex, I32 *descent) {
	assert(ctx->selected_fontstack < ctx->fontStacks.len);
	npfont__FontStack *fontStack = &ctx->fontStacks.items[ctx->selected_fontstack];
	const I32 absoluteFontStackIndex =
		(fontStackIndex < 0) ? fontStack->top + fontStackIndex : fontStackIndex;
	const I32 fontIndex = fontStack->stack[absoluteFontStackIndex].index;
	stbtt_GetFontVMetrics(&ctx->fonts.items[fontIndex], NULL, descent, NULL);
	return 0;
}

Int npfont_getLineGap(npfont_Ctx *ctx, I32 fontStackIndex, I32 *lineGap) {
	assert(ctx->selected_fontstack < ctx->fontStacks.len);
	npfont__FontStack *fontStack = &ctx->fontStacks.items[ctx->selected_fontstack];
	const I32 absoluteFontStackIndex =
		(fontStackIndex < 0) ? fontStack->top + fontStackIndex : fontStackIndex;
	const I32 fontIndex = fontStack->stack[absoluteFontStackIndex].index;
	stbtt_GetFontVMetrics(&ctx->fonts.items[fontIndex], NULL, NULL, lineGap);
	return 0;
}

Int npfont_getGlyphInfo(
	npfont_Ctx *ctx,
	U32 *codepoints,
	U32 codepointsLen,
	npfont_GlyphInfo *glyphInfo
) {
	npfont_Glyph glyph = {0};
	U32 mapIndex = 0;
	npfont_MapKey *mkey = NULL;
	npfont_MapValue *mval = NULL;
	Bool isFree = false;

	glyph.len = codepointsLen;
	glyph.codepoints = codepoints;
	mapIndex = npfont__mapIndexFromGlyph(ctx, &glyph, &isFree);
	if (isFree) {
		printf("isFree\n");
		npfont__loadSingleGlyph(ctx, &glyph);
		mapIndex = npfont__mapIndexFromGlyph(ctx, &glyph, &isFree);
		assert(!isFree);
	}

	mkey = &ctx->mapKeys[mapIndex];
	mval = &ctx->mapValues[mapIndex];

	glyphInfo->fontSize = mkey->fontSize;
	glyphInfo->xAdvance = mval->xAdvance;
	glyphInfo->xOffset = mval->xOffset;
	glyphInfo->yOffset = mval->yOffset;
	glyphInfo->textureIndex = mval->textureIndex;
	glyphInfo->src = mval->src;
	glyphInfo->dst.x = mval->xOffset;
	glyphInfo->dst.y = mval->yOffset;
	glyphInfo->dst.w = mval->width;
	glyphInfo->dst.h = mval->height;

	stbtt_GetFontVMetrics(
		&ctx->fonts.items[mkey->fontIndex],
		&glyphInfo->ascent,
		&glyphInfo->descent,
		&glyphInfo->lineGap
	);

	return 0;
}

#endif /* defined(NPFONT_IMPLEMENTATION) */
