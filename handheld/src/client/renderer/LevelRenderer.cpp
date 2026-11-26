#include "LevelRenderer.h"

#include "DirtyChunkSorter.h"
#include "DistanceChunkSorter.h"
#include "Chunk.h"
#include "TileRenderer.h"
#include "Tesselator.h"
#include "../Minecraft.h"
#include "../../util/Mth.h"
#include "../../util/Random.h"
#include "../../world/level/Level.h"
#include "../../world/level/LevelConstants.h"
#include "../../world/level/biome/Biome.h"
#include "../../world/entity/player/Player.h"
#include "../../world/level/tile/LevelEvent.h"
#include "../../world/level/tile/LeafTile.h"
#include "../../client/particle/ParticleEngine.h"
#include "../../client/particle/ParticleInclude.h"
#include "../sound/SoundEngine.h"
#include "culling/Culler.h"
#include "entity/EntityRenderDispatcher.h"
#include "../model/HumanoidModel.h"

#include "GameRenderer.h"
#include "../../AppPlatform.h"
#include "../../util/PerfTimer.h"
#include "Textures.h"
#include "tileentity/TileEntityRenderDispatcher.h"
#include "../particle/BreakingItemParticle.h"

#include "../../client/player/LocalPlayer.h"

#ifdef GFX_SMALLER_CHUNKS
/* static */ const int LevelRenderer::CHUNK_SIZE = 8;
#else
/* static */ const int LevelRenderer::CHUNK_SIZE = 16;
#endif

namespace {
	const float INDEV_OUTER_WATER_BRIGHTNESS = 0.87f;
	const float INDEV_OUTER_GRASS_FALLBACK_BRIGHTNESS = 0.82f;
	const float INDEV_OUTER_DIRT_FALLBACK_BRIGHTNESS = 0.78f;
	const float INDEV_OUTER_UNDERWATER_DIRT_BRIGHTNESS = 0.15f;

	void getNearestIndevBoundarySample(float cameraX, float cameraZ, int& sampleX, int& sampleZ) {
		sampleX = Mth::floor(cameraX);
		sampleZ = Mth::floor(cameraZ);
		if (sampleX < 0) sampleX = 0;
		else if (sampleX >= LEVEL_WIDTH) sampleX = LEVEL_WIDTH - 1;
		if (sampleZ < 0) sampleZ = 0;
		else if (sampleZ >= LEVEL_DEPTH) sampleZ = LEVEL_DEPTH - 1;
		if (cameraX < 0.0f || cameraX >= LEVEL_WIDTH || cameraZ < 0.0f || cameraZ >= LEVEL_DEPTH)
			return;
		const float edges[4] = { cameraX, (float)(LEVEL_WIDTH - 1) - cameraX,
			cameraZ, (float)(LEVEL_DEPTH - 1) - cameraZ };
		int nearest = 0;
		for (int i = 1; i < 4; ++i) if (edges[i] < edges[nearest]) nearest = i;
		if (nearest == 0) sampleX = 0;
		else if (nearest == 1) sampleX = LEVEL_WIDTH - 1;
		else if (nearest == 2) sampleZ = 0;
		else sampleZ = LEVEL_DEPTH - 1;
	}

	bool sampleIndevSkyBrightness(Level* level, int x, int z, float& brightness) {
		if (level == NULL || !level->hasChunk(x >> 4, z >> 4)) return false;
		const int y = Level::DEPTH - 1;
		if (level->getRawBrightness(x, y, z) <= 0) return false;
		brightness = level->getBrightness(x, y, z);
		return true;
	}

	bool sampleIndevBlockBrightness(Level* level, int x, int y, int z, float& brightness) {
		if (level == NULL || y < 0 || y >= Level::DEPTH ||
			!level->hasChunk(x >> 4, z >> 4)) return false;
		// Do not reject zero here: a submerged edge block can legitimately have
		// no sky light, and the outer dirt must match that real block exactly.
		brightness = level->getBrightness(x, y, z);
		return true;
	}
}


LevelRenderer::LevelRenderer( Minecraft* mc)
:	mc(mc),
	textures(mc->textures),
	level(NULL),
	cullStep(0),

	chunkLists(0),
	xChunks(0), yChunks(0), zChunks(0),

	chunks(NULL),
	sortedChunks(NULL),

	xMinChunk(0), yMinChunk(0), zMinChunk(0),
	xMaxChunk(0), yMaxChunk(0), zMaxChunk(0),

	lastViewDistance(-1),

	noEntityRenderFrames(2),
	totalEntities(0),
	renderedEntities(0),
	culledEntities(0),

	occlusionCheck(false),
	totalChunks(0), offscreenChunks(0), renderedChunks(0), occludedChunks(0), emptyChunks(0),

	chunkFixOffs(0),
	xOld(-9999), yOld(-9999), zOld(-9999),

	ticks(0),
	skyList(0), starList(0), darkList(0),
	tileRenderer(NULL),
	destroyProgress(0),
	xrayRenderActive(false),
	indevFloatingSurfaceCacheReady(false)
{
#ifdef USE_VBO
	// Pool must cover the largest possible dist. allChanged() caps dist at 1024 for
	// macOS/Linux and 400 for other platforms. Use the per-platform cap to size exactly.
#if defined(MACOS) || defined(LINUX) || defined(WIN32)
	static const int MAX_RENDER_DIST = 1024;
#else
	static const int MAX_RENDER_DIST = 256;
#endif
	{
		int maxW = MAX_RENDER_DIST / CHUNK_SIZE + 1;
		numListsOrBuffers = maxW * maxW * (128/CHUNK_SIZE) * 3;
	}
	chunkBuffers = new GLuint[numListsOrBuffers];
	glGenBuffers2(numListsOrBuffers, chunkBuffers);
	LOGI("numBuffers: %d\n", numListsOrBuffers);
#   if defined(OPENGL_ES) || defined(MACOS) || defined(LINUX) || defined(WIN32_WGL)
	// The desktop WGL backend uses the same fixed-function VBO path as the
	// other desktop renderers, so it needs the generated sky plane as well.
	glGenBuffers2(1, &skyBuffer);
	generateSky();
#   endif
#else
	int maxChunksWidth = 1024 / CHUNK_SIZE;
	numListsOrBuffers = maxChunksWidth * maxChunksWidth * maxChunksWidth * 3;
	chunkLists = glGenLists(numListsOrBuffers);
#endif
}

LevelRenderer::~LevelRenderer()
{
	#ifdef USE_VBO
	for (size_t i = 0; i < indevFloatingGroundMeshes.size(); ++i) {
		GLuint buffer = indevFloatingGroundMeshes[i].vboId;
		if (buffer) glDeleteBuffers(1, &buffer);
	}
	for (size_t i = 0; i < indevFloatingWaterMeshes.size(); ++i) {
		GLuint buffer = indevFloatingWaterMeshes[i].vboId;
		if (buffer) glDeleteBuffers(1, &buffer);
	}
	#endif
	delete tileRenderer;
	tileRenderer = NULL;

	deleteChunks();

#ifdef USE_VBO
	glDeleteBuffers(numListsOrBuffers, chunkBuffers);
#   if defined(OPENGL_ES) || defined(MACOS) || defined(LINUX) || defined(WIN32_WGL)
	glDeleteBuffers(1, &skyBuffer);
#   endif
	delete[] chunkBuffers;
#else
	glDeleteLists(numListsOrBuffers, chunkLists);
#endif
}

void LevelRenderer::generateSky() {
	Tesselator& t = Tesselator::instance;
	float yy;
	int s = 128;
	int d = (256 / s) + 2;
	yy = (float) (16);
	t.begin();

	skyVertexCount = 0;
	for (int xx = -s * d; xx <= s * d; xx += s) {
		for (int zz = -s * d; zz <= s * d; zz += s) {
			t.vertex((float) xx + 0,  yy, (float) zz + 0);
			t.vertex((float)(xx + s), yy, (float) zz + 0);
			t.vertex((float)(xx + s), yy, (float)(zz + s));
			t.vertex((float) xx + 0,  yy, (float)(zz + s));
			//LOGI("x, z: %d, %d\n", xx, zz);
			skyVertexCount += 4;
		}
	}

	t.end(true, skyBuffer);
	//LOGI("skyvertexcount: %d\n", skyVertexCount);
	//glEndList();
}

void LevelRenderer::setLevel( Level* level )
{
	if (this->level != NULL) {
		this->level->removeListener(this);
	}

	xOld = -9999;
	yOld = -9999;
	zOld = -9999;
	xrayRenderActive = false;

	EntityRenderDispatcher::getInstance()->setLevel(level);
	EntityRenderDispatcher::getInstance()->setMinecraft(mc);
	this->level = level;
	Tile::setAlphaTextures(level != NULL &&
		(level->getLevelData()->getWorldType() == WorldType::Alpha ||
		 level->getLevelData()->getWorldType() == WorldType::Indev ||
		 level->getLevelData()->getWorldType() == WorldType::EarlyInfdev));

	delete tileRenderer;
	tileRenderer = new TileRenderer(level);

	if (level != NULL) {
		level->addListener(this);
		allChanged();
	}
}

void LevelRenderer::allChanged()
{
	// Terrain tint is baked into chunk meshes, therefore update the shared
	// tile presentation flag immediately before scheduling their rebuild.
	Tile::setBetaVisuals(mc->options.betaVisuals);
	Tile::setBetaFancyGraphics(mc->options.betaVisuals && mc->options.fancyGraphics);
	Tile::setAlphaTextures(level != NULL &&
		(level->getLevelData()->getWorldType() == WorldType::Alpha ||
		 level->getLevelData()->getWorldType() == WorldType::Indev ||
		 level->getLevelData()->getWorldType() == WorldType::EarlyInfdev));
	deleteChunks();

#ifdef USE_VBO
	// Flush GPU pipeline so no in-flight draws reference old VBO data,
	// then orphan every buffer so MetalANGLE releases stale Metal backing.
	// This prevents GPU page faults when render distance changes cause a
	// different number of chunks to reuse the same VBO pool.
	glFinish();
	for (int i = 0; i < numListsOrBuffers; ++i) {
		glBindBuffer2(GL_ARRAY_BUFFER, chunkBuffers[i]);
		glBufferData2(GL_ARRAY_BUFFER, 0, NULL, GL_STATIC_DRAW);
	}
	glBindBuffer2(GL_ARRAY_BUFFER, 0);
#endif

	Tile::leaves->setFancy(mc->options.fancyGraphics);
	Tile::leaves_carried->setFancy(mc->options.fancyGraphics);
	lastViewDistance = mc->options.viewDistance & 7; // clamp to [0,7] — 0=far, 7=tiny

	// dist table: vd 0..7 → block distances (capped by maxChunksWidth in practice)
	static const int DIST_TABLE[8] = {512, 256, 128, 64, 768, 1024, 1536, 2048};
	int dist = DIST_TABLE[lastViewDistance];
	if (lastViewDistance <= 2 && mc->isPowerVR())
		dist = (int)((float)dist * 0.8f);
	LOGI("last: %d, power: %d\n", lastViewDistance, mc->isPowerVR());

	#if defined(RPI)
		dist *= 0.6f;
	#endif

#if defined(MACOS) || defined(LINUX) || defined(WIN32)
	if (dist > 1024) dist = 1024;
#else
	if (dist > 256) dist = 256;
#endif
	/*
	* if (Minecraft.FLYBY_MODE) { dist = 512 - CHUNK_SIZE * 2; }
	*/
	xChunks = (dist / LevelRenderer::CHUNK_SIZE) + 1;
	yChunks = (128 /  LevelRenderer::CHUNK_SIZE);
	zChunks = (dist / LevelRenderer::CHUNK_SIZE) + 1;
	chunksLength = xChunks * yChunks * zChunks;
	LOGI("chunksLength: %d. Distance: %d\n", chunksLength, dist);

	chunks = new Chunk*[chunksLength];
	sortedChunks = new Chunk*[chunksLength];

	int id = 0;
	int count = 0;

	xMinChunk = 0;
	yMinChunk = 0;
	zMinChunk = 0;
	xMaxChunk = xChunks;
	yMaxChunk = yChunks;
	zMaxChunk = zChunks;
	dirtyChunks.clear();
	//renderableTileEntities.clear();

	for (int x = 0; x < xChunks; x++) {
		for (int y = 0; y < yChunks; y++) {
			for (int z = 0; z < zChunks; z++) {
				const int c = getLinearCoord(x, y, z);
				Chunk* chunk = new Chunk(level, x * CHUNK_SIZE, y * CHUNK_SIZE, z * CHUNK_SIZE, CHUNK_SIZE, chunkLists + id, &chunkBuffers[id]);

				if (occlusionCheck) {
					chunk->occlusion_id = 0;//occlusionCheckIds.get(count);
				}
				chunk->occlusion_querying = false;
				chunk->occlusion_visible = true;
				chunk->visible = true;
				chunk->id = count++;
				chunk->setDirty();

				chunks[c] = chunk;
				sortedChunks[c] = chunk;
				chunk->queued = true;
				dirtyChunks.push_back(chunk);

				id += 3;
			}
		}
	}

	if (level != NULL) {
		Entity* player = mc->cameraTargetPlayer;
		if (player != NULL) {
			this->resortChunks(Mth::floor(player->x), Mth::floor(player->y), Mth::floor(player->z));
			DistanceChunkSorter distanceSorter(player);
			std::sort(sortedChunks, sortedChunks + chunksLength, distanceSorter);
		}
	}
	noEntityRenderFrames = 2;
}

void LevelRenderer::deleteChunks()
{
	if (!chunks) return;

	for (int z = 0; z < zChunks; ++z)
	for (int y = 0; y < yChunks; ++y)
	for (int x = 0; x < xChunks; ++x) {
		int c = getLinearCoord(x, y, z);
		delete chunks[c];
	}

	delete[] chunks;
	chunks = NULL;

	delete[] sortedChunks;
	sortedChunks = NULL;
}

void LevelRenderer::resortChunks( int xc, int yc, int zc )
{
	xc -= CHUNK_SIZE / 2;
	//yc -= CHUNK_SIZE / 2;
	zc -= CHUNK_SIZE / 2;
	// Keep the fixed-size chunk ring biased toward the direction the camera is
	// facing.  This gives every view-distance tier an extra two chunks (32
	// blocks) in front of the player without increasing the VBO pool or the
	// total number of loaded chunks.  The shortened rear edge is already
	// hidden by fog and is not part of the forward view.
	if (mc->cameraTargetPlayer != NULL) {
		const Vec3 look = mc->cameraTargetPlayer->getViewVector(1.0f);
		const int forwardBlocks = CHUNK_SIZE * 2;
		xc += (int)(look.x * forwardBlocks);
		zc += (int)(look.z * forwardBlocks);
	}
	xMinChunk = INT_MAX;
	yMinChunk = INT_MAX;
	zMinChunk = INT_MAX;
	xMaxChunk = INT_MIN;
	yMaxChunk = INT_MIN;
	zMaxChunk = INT_MIN;

	int dirty = 0;

	int s2 = xChunks * CHUNK_SIZE;
	int s1 = s2 / 2;

	for (int x = 0; x < xChunks; x++) {
		int xx = x * CHUNK_SIZE;

		int xOff = (xx + s1 - xc);
		if (xOff < 0) xOff -= (s2 - 1);
		xOff /= s2;
		xx -= xOff * s2;

		if (xx < xMinChunk) xMinChunk = xx;
		if (xx > xMaxChunk) xMaxChunk = xx;

		for (int z = 0; z < zChunks; z++) {
			int zz = z * CHUNK_SIZE;
			int zOff = (zz + s1 - zc);
			if (zOff < 0) zOff -= (s2 - 1);
			zOff /= s2;
			zz -= zOff * s2;

			if (zz < zMinChunk) zMinChunk = zz;
			if (zz > zMaxChunk) zMaxChunk = zz;

			for (int y = 0; y < yChunks; y++) {
				int yy = y * CHUNK_SIZE;
				if (yy < yMinChunk) yMinChunk = yy;
				if (yy > yMaxChunk) yMaxChunk = yy;

				Chunk* chunk = chunks[(z * yChunks + y) * xChunks + x];
				bool wasDirty = chunk->isDirty();
				chunk->setPos(xx, yy, zz);
				if (!wasDirty && chunk->isDirty()) {
					chunk->queued = true;
					dirtyChunks.push_back(chunk);
					++dirty;
				}
			}
		}
	}
}

int LevelRenderer::render( Mob* player, int layer, float alpha )
{
	if (mc->options.viewDistance != lastViewDistance) {
		allChanged();
	}

	TIMER_PUSH("sortchunks");
	for (int i = 0; i < 10; i++) {
		chunkFixOffs = (chunkFixOffs + 1) % chunksLength;
		Chunk* c = chunks[chunkFixOffs];
		if (c->isDirty() && !c->queued) {
			c->queued = true;
			dirtyChunks.push_back(c);
		}
	}

	if (layer == 0) {
		totalChunks = 0;
		offscreenChunks = 0;
		occludedChunks = 0;
		renderedChunks = 0;
		emptyChunks = 0;
	}

	float xOff = player->xOld + (player->x - player->xOld) * alpha;
	float yOff = player->yOld + (player->y - player->yOld) * alpha;
	float zOff = player->zOld + (player->z - player->zOld) * alpha;

	float xd = player->x - xOld;
	float yd = player->y - yOld;
	float zd = player->z - zOld;
	if (xd * xd + yd * yd + zd * zd > 4 * 4) {
		xOld = player->x;
		yOld = player->y;
		zOld = player->z;

		resortChunks(Mth::floor(player->x), Mth::floor(player->y), Mth::floor(player->z));
		DistanceChunkSorter distanceSorter(player);
		std::sort(sortedChunks, sortedChunks + chunksLength, distanceSorter);
	}

	int count = 0;
	if (occlusionCheck && !mc->options.anaglyph3d && layer == 0) {
		int from = 0;
		int to = 16;
		//checkQueryResults(from, to);
		for (int i = from; i < to; i++) {
			sortedChunks[i]->occlusion_visible = true;
		}

		count += renderChunks(from, to, layer, alpha);

		do {
			from = to;
			to = to * 2;
			if (to > chunksLength) to = chunksLength;

			glDisable2(GL_TEXTURE_2D);
			glDisable2(GL_LIGHTING);
			glDisable2(GL_ALPHA_TEST);
			glDisable2(GL_FOG);

			glColorMask(false, false, false, false);
			glDepthMask(false);
			//checkQueryResults(from, to);
			glPushMatrix2();
			float xo = 0;
			float yo = 0;
			float zo = 0;
			for (int i = from; i < to; i++) {
				if (sortedChunks[i]->isEmpty()) {
					sortedChunks[i]->visible = false;
					continue;
				}
				if (!sortedChunks[i]->visible) {
					sortedChunks[i]->occlusion_visible = true;
				}

				if (sortedChunks[i]->visible && !sortedChunks[i]->occlusion_querying) {
					float dist = Mth::sqrt(sortedChunks[i]->distanceToSqr(player));

					int frequency = (int) (1 + dist / 128);

					if (ticks % frequency == i % frequency) {
						Chunk* chunk = sortedChunks[i];
						float xt = (float) (chunk->x - xOff);
						float yt = (float) (chunk->y - yOff);
						float zt = (float) (chunk->z - zOff);
						float xdd = xt - xo;
						float ydd = yt - yo;
						float zdd = zt - zo;

						if (xdd != 0 || ydd != 0 || zdd != 0) {
							glTranslatef2(xdd, ydd, zdd);
							xo += xdd;
							yo += ydd;
							zo += zdd;
						}

						sortedChunks[i]->renderBB();
						sortedChunks[i]->occlusion_querying = true;
					}
				}
			}
			glPopMatrix2();
			glColorMask(true, true, true, true);
			glDepthMask(true);
			glEnable2(GL_TEXTURE_2D);
			glEnable2(GL_ALPHA_TEST);
			glEnable2(GL_FOG);

			count += renderChunks(from, to, layer, alpha);

		} while (to < chunksLength);

	} else {
		TIMER_POP_PUSH("render");
		count += renderChunks(0, chunksLength, layer, alpha);
	}

	TIMER_POP();
	return count;
}

void LevelRenderer::updateXrayRenderState(Mob* player)
{
	bool active = false;

	// Java spectator mode suppresses the inside-block overlay only when the
	// camera head is actually inside an opaque full block.  Merely touching a
	// block must not enable the effect.
	if (level != NULL && player != NULL && mc->isCreativeMode()
		&& mc->options.debugScreenEnabled && mc->options.isFlying &&
		player->noPhysics) {
		const int headX = Mth::floor(player->x);
		const int headY = Mth::floor(player->y + player->getHeadHeight());
		const int headZ = Mth::floor(player->z);
		active = level->isSolidRenderTile(headX, headY, headZ);
	}

	xrayRenderActive = active;
}

void LevelRenderer::renderDebug(const AABB& b, float a) const {
	float x0 = b.x0;
	float x1 = b.x1;
	float y0 = b.y0;
	float y1 = b.y1;
	float z0 = b.z0;
	float z1 = b.z1;
	float u0 = 0, v0 = 0;
	float u1 = 1, v1 = 1;

	glEnable2(GL_BLEND);
	glBlendFunc2(GL_DST_COLOR, GL_SRC_COLOR);
	glDisable2(GL_TEXTURE_2D);
	glColor4f2(1, 1, 1, 1);

	textures->loadAndBindTexture("terrain.png");

	Tesselator& t = Tesselator::instance;
	t.begin();
	t.color(255, 255, 255, 255);

	t.offset(((Mob*)mc->player)->getPos(a).negated());

	// up
	t.vertexUV(x0, y0, z1, u0, v1);
	t.vertexUV(x0, y0, z0, u0, v0);
	t.vertexUV(x1, y0, z0, u1, v0);
	t.vertexUV(x1, y0, z1, u1, v1);

	// down
	t.vertexUV(x1, y1, z1, u1, v1);
	t.vertexUV(x1, y1, z0, u1, v0);
	t.vertexUV(x0, y1, z0, u0, v0);
	t.vertexUV(x0, y1, z1, u0, v1);

	// north
	t.vertexUV(x0, y1, z0, u1, v0);
	t.vertexUV(x1, y1, z0, u0, v0);
	t.vertexUV(x1, y0, z0, u0, v1);
	t.vertexUV(x0, y0, z0, u1, v1);

	// south
	t.vertexUV(x0, y1, z1, u0, v0);
	t.vertexUV(x0, y0, z1, u0, v1);
	t.vertexUV(x1, y0, z1, u1, v1);
	t.vertexUV(x1, y1, z1, u1, v0);

	// west
	t.vertexUV(x0, y1, z1, u1, v0);
	t.vertexUV(x0, y1, z0, u0, v0);
	t.vertexUV(x0, y0, z0, u0, v1);
	t.vertexUV(x0, y0, z1, u1, v1);

	// east
	t.vertexUV(x1, y0, z1, u0, v1);
	t.vertexUV(x1, y0, z0, u1, v1);
	t.vertexUV(x1, y1, z0, u1, v0);
	t.vertexUV(x1, y1, z1, u0, v0);

	t.offset(0, 0, 0);
	t.draw();

	glEnable2(GL_TEXTURE_2D);
	glDisable2(GL_BLEND);
}

void LevelRenderer::render(const AABB& b) const
{
	Tesselator& t = Tesselator::instance;

	glColor4f2(1, 1, 1, 1);

	textures->loadAndBindTexture("terrain.png");

	//t.begin();
	t.color(255, 255, 255, 255);

	t.offset(((Mob*)mc->player)->getPos(0).negated());

	t.begin(GL_LINE_STRIP);
	t.vertex(b.x0, b.y0, b.z0);
	t.vertex(b.x1, b.y0, b.z0);
	t.vertex(b.x1, b.y0, b.z1);
	t.vertex(b.x0, b.y0, b.z1);
	t.vertex(b.x0, b.y0, b.z0);
	t.draw();

	t.begin(GL_LINE_STRIP);
	t.vertex(b.x0, b.y1, b.z0);
	t.vertex(b.x1, b.y1, b.z0);
	t.vertex(b.x1, b.y1, b.z1);
	t.vertex(b.x0, b.y1, b.z1);
	t.vertex(b.x0, b.y1, b.z0);
	t.draw();

	t.begin(GL_LINES);
	t.vertex(b.x0, b.y0, b.z0);
	t.vertex(b.x0, b.y1, b.z0);
	t.vertex(b.x1, b.y0, b.z0);
	t.vertex(b.x1, b.y1, b.z0);
	t.vertex(b.x1, b.y0, b.z1);
	t.vertex(b.x1, b.y1, b.z1);
	t.vertex(b.x0, b.y0, b.z1);
	t.vertex(b.x0, b.y1, b.z1);

	t.offset(0, 0, 0);
	t.draw();
}

//void LevelRenderer::checkQueryResults( int from, int to )
//{
//	for (int i = from; i < to; i++) {
//		if (sortedChunks[i]->occlusion_querying) {
//			// I wanna do a fast occusion culler here.
//		}
//	}
//}

int LevelRenderer::renderChunks( int from, int to, int layer, float alpha )
{
	_renderChunks.clear();
	int count = 0;
	for (int i = from; i < to; i++) {
		if (layer == 0) {
			totalChunks++;
			if (sortedChunks[i]->empty[layer]) emptyChunks++;
			else if (!sortedChunks[i]->visible) offscreenChunks++;
			else if (occlusionCheck && !sortedChunks[i]->occlusion_visible) occludedChunks++;
			else renderedChunks++;
		}

		if (!sortedChunks[i]->empty[layer] && sortedChunks[i]->visible && sortedChunks[i]->occlusion_visible) {
			int list = sortedChunks[i]->getList(layer);
			if (list >= 0) {
				_renderChunks.push_back(sortedChunks[i]);
				count++;
			}
		}
	}

	Mob* player = mc->cameraTargetPlayer;
	float xOff = player->xOld + (player->x - player->xOld) * alpha;
	float yOff = player->yOld + (player->y - player->yOld) * alpha;
	float zOff = player->zOld + (player->z - player->zOld) * alpha;

	//int lists = 0;
	renderList.clear();
	renderList.init(xOff, yOff, zOff);

	for (unsigned int i = 0; i < _renderChunks.size(); ++i) {
		Chunk* chunk = _renderChunks[i];
		#if defined(USE_VBO) || defined(MCPE_CLIENT_MESH)
			renderList.addR(chunk->getRenderChunk(layer));
		#else
			renderList.add(chunk->getList(layer));
		#endif
		renderList.next();
	}

	renderSameAsLast(layer, alpha);

	return count;
}

void LevelRenderer::renderSameAsLast( int layer, float alpha )
{
	renderList.render();
}

void LevelRenderer::tick()
{
	ticks++;
}

bool LevelRenderer::updateDirtyChunks( Mob* player, bool force )
{
	bool slow = false;

	if (slow) {
		DirtyChunkSorter dirtySorter(player);
		std::sort(dirtyChunks.begin(), dirtyChunks.end(), dirtySorter);
		int s = dirtyChunks.size() - 1;
		int amount = dirtyChunks.size();
		for (int i = 0; i < amount; i++) {
			Chunk* chunk = dirtyChunks[s-i];
			if (!force) {
				if (chunk->distanceToSqr(player) > 16 * 16) {
					if (chunk->visible) {
						if (i >= MAX_VISIBLE_REBUILDS_PER_FRAME) return false;
					} else {
						if (i >= MAX_INVISIBLE_REBUILDS_PER_FRAME) return false;
					}
				}
			} else {
				if (!chunk->visible) continue;
			}
			chunk->rebuild();

			dirtyChunks.erase( std::find(dirtyChunks.begin(), dirtyChunks.end(), chunk) ); // @q: s-i?
			chunk->setClean();
		}

		return dirtyChunks.size() == 0;
	} else {
		static const float MaxFrameTime = 1.0f / 60.0f;
		static const int   MaxChunksPerFrame = 32;

		// Sort closest-first (DirtyChunkSorter is farthest-first, so closest ends up at back)
		DirtyChunkSorter dirtyChunkSorter(player);
		std::sort(dirtyChunks.begin(), dirtyChunks.end(), dirtyChunkSorter);

		Stopwatch chunkWatch;
		chunkWatch.start();

		int rebuilt = 0;
		while (!dirtyChunks.empty()) {
			Chunk* chunk = dirtyChunks.back();
			if (force && !chunk->visible) {
				dirtyChunks.pop_back();
				chunk->setClean();
				continue;
			}
			float ttt = chunkWatch.stopContinue();
			if (ttt >= MaxFrameTime || rebuilt >= MaxChunksPerFrame) break;
			chunk->rebuild();
			chunk->setClean();
			dirtyChunks.pop_back();
			rebuilt++;
		}

		return dirtyChunks.empty();
	}
}

void LevelRenderer::renderHit( Player* player, const HitResult& h, int mode, /*ItemInstance*/void* inventoryItem, float a )
{
	if (mode == 0) {
		if (destroyProgress > 0) {
			Tesselator& t = Tesselator::instance;
			glEnable2(GL_BLEND);
			glBlendFunc2(GL_DST_COLOR, GL_SRC_COLOR);

			textures->loadAndBindTexture("terrain.png");
			glPushMatrix2();

			int tileId = level->getTile(h.x, h.y, h.z);
			Tile* tile = tileId > 0 ? Tile::tiles[tileId] : NULL;
			//glDisable2(GL_ALPHA_TEST);

			glPolygonOffset(-3.0f, -3.0f);
			glEnable2(GL_POLYGON_OFFSET_FILL);
			t.begin();
			t.color(1.0f, 1.0f, 1.0f, 0.5f);
			t.noColor();
			float xo = player->xOld + (player->x - player->xOld) * a;
			float yo = player->yOld + (player->y - player->yOld) * a;
			float zo = player->zOld + (player->z - player->zOld) * a;

			t.offset(-xo, -yo, -zo);
			//t.noColor();

			if (tile == NULL) tile = Tile::rock;
			const int progress = (int) (destroyProgress * 10);
			tileRenderer->tesselateInWorld(tile, h.x, h.y, h.z, 15 * 16 + progress);

			t.draw();
			t.offset(0, 0, 0);
			glPolygonOffset(0.0f, 0.0f);
			glDisable2(GL_POLYGON_OFFSET_FILL);
			//glDisable2(GL_ALPHA_TEST);
			glDisable2(GL_BLEND);

			glDepthMask(true);
			glPopMatrix2();
		}
	}
	//else if (inventoryItem != NULL) {
	//          glBlendFunc2(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	//          float br = ((float) (util.Mth::sin(System.currentTimeMillis() / 100.0f)) * 0.2f + 0.8f);
	//          glColor4f2(br, br, br, ((float) (util.Mth::sin(System.currentTimeMillis() / 200.0f)) * 0.2f + 0.5f));

	//          int id = textures.loadTexture("terrain.png");
	//          glBindTexture2(GL_TEXTURE_2D, id);
	//          int x = h.x;
	//          int y = h.y;
	//          int z = h.z;
	//          if (h.f == 0) y--;
	//          if (h.f == 1) y++;
	//          if (h.f == 2) z--;
	//          if (h.f == 3) z++;
	//          if (h.f == 4) x--;
	//          if (h.f == 5) x++;
	//          /*
	//           * t.begin(); t.noColor(); Tile.tiles[tileType].tesselate(level, x,
	//           * y, z, t); t.end();
	//           */
	//      }
}

void LevelRenderer::renderHitOutline( Player* player, const HitResult& h, int mode, /*ItemInstance*/void* inventoryItem, float a )
{
	if (mode == 0 && h.type == TILE) {
		glEnable2(GL_BLEND);
		glBlendFunc2(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glColor4f2(0, 0, 0, 0.4f);
		glLineWidth(1.0f);
		glDisable2(GL_TEXTURE_2D);
		glDepthMask(false);
		float ss = 0.002f;
		int tileId = level->getTile(h.x, h.y, h.z);

		if (tileId > 0) {
			Tile::tiles[tileId]->updateShape(level, h.x, h.y, h.z);
			float xo = player->xOld + (player->x - player->xOld) * a;
			float yo = player->yOld + (player->y - player->yOld) * a;
			float zo = player->zOld + (player->z - player->zOld) * a;
			render(Tile::tiles[tileId]->getTileAABB(level, h.x, h.y, h.z).grow(ss, ss, ss).cloneMove(-xo, -yo, -zo));
		}
		glDepthMask(true);
		glEnable2(GL_TEXTURE_2D);
		glDisable2(GL_BLEND);
	}
}

void LevelRenderer::setDirty( int x0, int y0, int z0, int x1, int y1, int z1 )
{
	int _x0 = Mth::intFloorDiv(x0, CHUNK_SIZE);
	int _y0 = Mth::intFloorDiv(y0, CHUNK_SIZE);
	int _z0 = Mth::intFloorDiv(z0, CHUNK_SIZE);
	int _x1 = Mth::intFloorDiv(x1, CHUNK_SIZE);
	int _y1 = Mth::intFloorDiv(y1, CHUNK_SIZE);
	int _z1 = Mth::intFloorDiv(z1, CHUNK_SIZE);

	for (int x = _x0; x <= _x1; x++) {
		int xx = x % xChunks;
		if (xx < 0) xx += xChunks;
		for (int y = _y0; y <= _y1; y++) {
			int yy = y % yChunks;
			if (yy < 0) yy += yChunks;
			for (int z = _z0; z <= _z1; z++) {
				int zz = z % zChunks;
				if (zz < 0) zz += zChunks;

				int p = ((zz) * yChunks + (yy)) * xChunks + (xx);
				Chunk* chunk = chunks[p];
				if (!chunk->isDirty()) {
					dirtyChunks.push_back(chunk);
					chunk->setDirty();
				}
			}
		}
	}
}

void LevelRenderer::tileChanged( int x, int y, int z)
{
	setDirty(x - 1, y - 1, z - 1, x + 1, y + 1, z + 1);
}


void LevelRenderer::setTilesDirty( int x0, int y0, int z0, int x1, int y1, int z1 )
{
	setDirty(x0 - 1, y0 - 1, z0 - 1, x1 + 1, y1 + 1, z1 + 1);
}


void LevelRenderer::cull( Culler* culler, float a )
{
	for (int i = 0; i < chunksLength; i++) {
		if (!chunks[i]->isEmpty()) {
			if (!chunks[i]->visible || ((i + cullStep) & 15) == 0) {
				chunks[i]->cull(culler);
			}
		}
	}
	cullStep++;
}

void LevelRenderer::skyColorChanged()
{
	for (int i = 0; i < chunksLength; i++) {
		if (chunks[i]->skyLit) {
			if (!chunks[i]->isDirty()) {
				chunks[i]->queued = true;
				dirtyChunks.push_back(chunks[i]);
				chunks[i]->setDirty();
			}
		}
	}
}

bool entityRenderPredicate(const Entity* a, const Entity* b) {
	return a->entityRendererId < b->entityRendererId;
}

void LevelRenderer::renderEntities(Vec3 cam, Culler* culler, float a) {
    if (noEntityRenderFrames > 0) {
        noEntityRenderFrames--;
        return;
    }

	TIMER_PUSH("prepare");
    TileEntityRenderDispatcher::getInstance()->prepare(level, textures, mc->font, mc->cameraTargetPlayer, a);
    EntityRenderDispatcher::getInstance()->prepare(level, mc->font, mc->cameraTargetPlayer, &mc->options, a);

    totalEntities = 0;
    renderedEntities = 0;
    culledEntities = 0;

	Entity* player = mc->cameraTargetPlayer;
    EntityRenderDispatcher::xOff = TileEntityRenderDispatcher::xOff = (player->xOld + (player->x - player->xOld) * a);
    EntityRenderDispatcher::yOff = TileEntityRenderDispatcher::yOff = (player->yOld + (player->y - player->yOld) * a);
    EntityRenderDispatcher::zOff = TileEntityRenderDispatcher::zOff = (player->zOld + (player->z - player->zOld) * a);

	glEnableClientState2(GL_VERTEX_ARRAY);
	glEnableClientState2(GL_TEXTURE_COORD_ARRAY);

	TIMER_POP_PUSH("entities");
	const EntityList& entities = level->getAllEntities();
	totalEntities = entities.size();
	if (totalEntities > 0) {
		Entity** toRender = new Entity*[totalEntities];
		for (int i = 0; i < totalEntities; i++) {
			Entity* entity = entities[i];

				// Expand BB slightly so entities at the frustum edge aren't incorrectly culled
			if (entity->shouldRender(cam) && culler->isVisible(entity->bb.grow(0.5f, 0.5f, 0.5f)))
			{
				if (entity == mc->cameraTargetPlayer && mc->options.thirdPersonView == 0 && mc->cameraTargetPlayer->isPlayer() && !((Player*)mc->cameraTargetPlayer)->isSleeping()) continue;
				if (entity == mc->cameraTargetPlayer && !mc->options.thirdPersonView)
					continue;
				if (!level->hasChunkAt(Mth::floor(entity->x), Mth::floor(entity->y), Mth::floor(entity->z)))
					continue;

				toRender[renderedEntities++] = entity;
				//EntityRenderDispatcher::getInstance()->render(entity, a);
			}
		}

		if (renderedEntities > 0) {
			std::sort(&toRender[0], &toRender[renderedEntities], entityRenderPredicate);
			for (int i = 0; i < renderedEntities; ++i) {
				EntityRenderDispatcher* disp = EntityRenderDispatcher::getInstance();
				disp->render(toRender[i], a);
			}
		}

		delete[] toRender;
	}

    TIMER_POP_PUSH("tileentities");
    for (unsigned int i = 0; i < level->tileEntities.size(); i++) {
        TileEntityRenderDispatcher::getInstance()->render(level->tileEntities[i], a);
    }

	glDisableClientState2(GL_VERTEX_ARRAY);
	glDisableClientState2(GL_TEXTURE_COORD_ARRAY);

	TIMER_POP();
}

std::string LevelRenderer::gatherStats1() {
	std::stringstream ss;
	ss << "C: " << renderedChunks << "/" << totalChunks << ". F: " << offscreenChunks << ", O: " << occludedChunks << ", E: " << emptyChunks << "\n";
    return ss.str();
}

//
//    /*public*/ std::string gatherStats2() {
//        return "E: " + renderedEntities + "/" + totalEntities + ". B: " + culledEntities + ", I: " + ((totalEntities - culledEntities) - renderedEntities);
//    }
//
//    int[] toRender = new int[50000];
//    IntBuffer resultBuffer = MemoryTracker.createIntBuffer(64);

void LevelRenderer::renderSky(float alpha) {
    if (mc->level->dimension->foggy) return;

    glDisable2(GL_TEXTURE_2D);
    Vec3 sc = level->getSkyColor(mc->cameraTargetPlayer, alpha);
    float sr = (float) sc.x;
    float sg = (float) sc.y;
    float sb = (float) sc.z;// + 0.5f;

    if (mc->options.anaglyph3d) {
        float srr = (sr * 30.0f + sg * 59.0f + sb * 11.0f) / 100.0f;
        float sgg = (sr * 30.0f + sg * 70.0f) / (100.0f);
        float sbb = (sr * 30.0f + sb * 70.0f) / (100.0f);

        sr = srr;
        sg = sgg;
        sb = sbb;
    }
    glColor4f2(sr, sg, Mth::Min(1.0f, sb), 1);

    //Tesselator& t = Tesselator::instance;

    glEnable2(GL_FOG);
    glColor4f2(sr, sg, sb, 1.0f);

#if defined(OPENGL_ES) || defined(MACOS) || defined(LINUX) || defined(WIN32_WGL)
	drawArrayVT(skyBuffer, skyVertexCount);
#endif
    glEnable2(GL_TEXTURE_2D);
}

void LevelRenderer::renderBetaSky(float alpha) {
	if (mc->level->dimension->foggy) return;
	glDisable2(GL_TEXTURE_2D);
	Vec3 sc = level->getBetaSkyColor(mc->cameraTargetPlayer, alpha);
	glColor4f2(sc.x, sc.y, sc.z, 1.0f);
	glEnable2(GL_FOG);
#if defined(OPENGL_ES) || defined(MACOS) || defined(LINUX) || defined(WIN32_WGL)
	drawArrayVT(skyBuffer, skyVertexCount);
#endif

	// Matches Beta's rotating celestial layers.  These two images are the
	// original Beta terrain/sun.png and terrain/moon.png assets.
	glDisable2(GL_FOG);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE);
	// Binding a texture does not enable GL_TEXTURE_2D.  The sky plane above
	// intentionally disabled it, so enable it again before the sun/moon batch.
	glEnable2(GL_TEXTURE_2D);
	glPushMatrix2();
	// X is east/west and Z is north/south in the F3 coordinate display.
	// Rotate the celestial path around Z so the sun rises in the east and
	// sets in the west instead of travelling along the north/south axis.
	glRotatef2(level->getSunAngle(alpha) * Mth::RADDEG, 0, 0, 1);
	Tesselator& t = Tesselator::instance;
	textures->loadAndBindTexture("terrain/sun.png");
	t.begin();
	t.color(1.0f, 1.0f, 1.0f, 1.0f);
	t.vertexUV(-30, 100, -30, 0, 0); t.vertexUV(30, 100, -30, 1, 0);
	t.vertexUV(30, 100, 30, 1, 1); t.vertexUV(-30, 100, 30, 0, 1);
	t.endOverrideAndDraw();
	if (level->getLevelData()->getWorldType() != WorldType::Sky) {
		textures->loadAndBindTexture("terrain/moon.png");
		t.begin();
		t.color(1.0f, 1.0f, 1.0f, 1.0f);
		t.vertexUV(-20, -100, 20, 1, 1); t.vertexUV(20, -100, 20, 0, 1);
		t.vertexUV(20, -100, -20, 0, 0); t.vertexUV(-20, -100, -20, 1, 0);
		t.endOverrideAndDraw();
	}
	glPopMatrix2();
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glDisable(GL_BLEND);
	glEnable2(GL_TEXTURE_2D);
}

void LevelRenderer::renderClouds( float alpha ) {
	//if (!mc->level->dimension->isNaturalDimension()) return;
	glEnable2(GL_TEXTURE_2D);
	glDisable(GL_CULL_FACE);
	float yOffs = (float) (mc->player->yOld + (mc->player->y - mc->player->yOld) * alpha);
	int s = 32;
	int d = 256 / s;
	Tesselator& t = Tesselator::instance;

	//glBindTexture(GL_TEXTURE_2D, texturesloadTexture("/environment/clouds.png"));
	textures->loadAndBindTexture("environment/clouds.png");
	
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	Vec3 cc = level->getCloudColor(alpha);
	float cr = (float) cc.x;
	float cg = (float) cc.y;
	float cb = (float) cc.z;

	float scale = 1 / 2048.0f;

	float time = (ticks + alpha);
	float xo = mc->player->xo + (mc->player->x - mc->player->xo) * alpha + time * 0.03f;
	float zo = mc->player->zo + (mc->player->z - mc->player->zo) * alpha;
	int xOffs = Mth::floor(xo / 2048);
	int zOffs = Mth::floor(zo / 2048);
	xo -= xOffs * 2048;
	zo -= zOffs * 2048;

	const int worldType = level->getLevelData()->getWorldType();
	const bool indevFloating = worldType == WorldType::Indev &&
		level->getLevelData()->getIndevType() == IndevType::Floating;
	float cloudHeight = worldType == WorldType::Sky ? 9.0f : (indevFloating ? -16.0f : 128.0f);
	float yy = cloudHeight - yOffs + 0.33f;//mc->player->y + 1;
	float uo = (float) (xo * scale);
	float vo = (float) (zo * scale);
	t.begin();

	t.color(cr, cg, cb, 0.8f);
	for (int xx = -s * d; xx < +s * d; xx += s) {
		for (int zz = -s * d; zz < +s * d; zz += s) {
			t.vertexUV((float)xx, yy, (float)zz + s, xx * scale + uo, (zz + s) * scale + vo);
			t.vertexUV((float)xx + s, yy, (float)zz + s, (xx + s) * scale + uo, (zz + s) * scale + vo);
			t.vertexUV((float)xx + s, yy, (float)zz, (xx + s) * scale + uo, zz * scale + vo);
			t.vertexUV((float)xx, yy, (float)zz, xx * scale + uo, zz * scale + vo);
		}
	}
	t.endOverrideAndDraw();
	glColor4f(1, 1, 1, 1.0f);
	glDisable(GL_BLEND);
	glEnable(GL_CULL_FACE);
}

void LevelRenderer::buildIndevFloatingSurfaceCache() {
	if (indevFloatingSurfaceCacheReady)
		return;

#ifdef USE_VBO
	const int radius = 200;
	const int batchColumns = 64;
	auto buildPlane = [&](int texture, std::vector<RenderChunk>& meshes,
		float brightness) {
		const float u0 = (float)((texture & 15) * 16) / 256.0f;
		const float u1 = (float)((texture & 15) * 16 + 15.99f) / 256.0f;
		const float v0 = (float)((texture >> 4) * 16) / 512.0f;
		const float v1 = (float)((texture >> 4) * 16 + 15.99f) / 512.0f;
		Tesselator& t = Tesselator::instance;
		for (int x = -radius; x < radius; ++x) {
			if ((x + radius) % batchColumns == 0) {
				t.begin();
				t.color(brightness, brightness, brightness, 1.0f);
			}
			for (int z = -radius; z < radius; ++z) {
				const float dx = (float)x + 0.5f;
				const float dz = (float)z + 0.5f;
				if (dx * dx + dz * dz > radius * radius)
					continue;
				t.vertexUV((float)x, 0.0f, (float)z + 1.0f, u0, v1);
				t.vertexUV((float)x + 1.0f, 0.0f, (float)z + 1.0f, u1, v1);
				t.vertexUV((float)x + 1.0f, 0.0f, (float)z, u1, v0);
				t.vertexUV((float)x, 0.0f, (float)z, u0, v0);
			}
			if (((x + radius + 1) % batchColumns == 0) || x + 1 == radius) {
				GLuint buffer = 0;
				glGenBuffers2(1, &buffer);
				if (buffer != 0) {
					RenderChunk mesh = t.end(true, buffer);
					if (mesh.vertexCount > 0)
						meshes.push_back(mesh);
					else
						glDeleteBuffers(1, &buffer);
				} else {
					t.endOverrideAndDraw();
				}
			}
		}
	};
	buildPlane(Tile::dirt->getTexture(1), indevFloatingGroundMeshes,
		INDEV_OUTER_UNDERWATER_DIRT_BRIGHTNESS);
	buildPlane(Tile::calmWater->getTexture(1), indevFloatingWaterMeshes,
#if defined(MCPE_UWP)
		1.0f);
#else
		INDEV_OUTER_WATER_BRIGHTNESS);
#endif
	glBindBuffer2(GL_ARRAY_BUFFER, 0);
	indevFloatingSurfaceCacheReady = !indevFloatingGroundMeshes.empty() &&
		!indevFloatingWaterMeshes.empty();
	if (!indevFloatingSurfaceCacheReady) {
		for (size_t i = 0; i < indevFloatingGroundMeshes.size(); ++i) {
			GLuint buffer = indevFloatingGroundMeshes[i].vboId;
			glDeleteBuffers(1, &buffer);
		}
		for (size_t i = 0; i < indevFloatingWaterMeshes.size(); ++i) {
			GLuint buffer = indevFloatingWaterMeshes[i].vboId;
			glDeleteBuffers(1, &buffer);
		}
		indevFloatingGroundMeshes.clear();
		indevFloatingWaterMeshes.clear();
	}
#endif
}

void LevelRenderer::drawIndevFloatingSurface(const std::vector<RenderChunk>& meshes, RenderList& list,
	float cameraX, float surfaceY, float cameraZ, float colorMultiplier) {
	if (meshes.empty())
		return;
	const float fractionalX = cameraX - (float)Mth::floor(cameraX);
	const float fractionalZ = cameraZ - (float)Mth::floor(cameraZ);
	list.clear();
	list.init(fractionalX, -surfaceY, fractionalZ);
	for (size_t i = 0; i < meshes.size(); ++i) {
		list.addR(meshes[i]);
		list.next();
	}
	#if defined(MCPE_UWP)
	glVertexColorMultiplier_shader(colorMultiplier, colorMultiplier, colorMultiplier, 1.0f);
	#endif
	list.render();
	#if defined(MCPE_UWP)
	glVertexColorMultiplier_shader(1.0f, 1.0f, 1.0f, 1.0f);
	#endif
	// Subsequent UWP paths may supply client-memory vertex pointers.
	glBindBuffer2(GL_ARRAY_BUFFER, 0);
}

void LevelRenderer::renderIndevGround(float alpha) {
	// Match Old world's Fast Graphics path: skip every distant Indev boundary
	// surface, including the Floating VBO cache, when fancy graphics are off.
	if (!mc->options.fancyGraphics || level == NULL || mc->player == NULL ||
		level->getLevelData()->getWorldType() != WorldType::Indev)
		return;
	const int indevType = level->getLevelData()->getIndevType();
	const bool island = indevType == IndevType::Island;
	const bool floating = indevType == IndevType::Floating;
	if (!island && !floating && indevType != IndevType::Inland && indevType != IndevType::Flat)
		return;

	const float cameraX = mc->player->xOld + (mc->player->x - mc->player->xOld) * alpha;
	const float cameraY = mc->player->yOld + (mc->player->y - mc->player->yOld) * alpha;
	const float cameraZ = mc->player->zOld + (mc->player->z - mc->player->zOld) * alpha;
	// Reuse a nearby boundary column's already-computed world lighting. A few
	// samples per frame keep the distant surface in step with day/night lighting
	// without running light propagation or sampling every outer quad.
	int edgeSampleX, edgeSampleZ;
	getNearestIndevBoundarySample(cameraX, cameraZ, edgeSampleX, edgeSampleZ);
	float edgeSurfaceBrightness = INDEV_OUTER_GRASS_FALLBACK_BRIGHTNESS;
	float edgeSideBrightness = INDEV_OUTER_DIRT_FALLBACK_BRIGHTNESS;
	// Sample above the highest terrain: a fixed Y=32/33 can be inside a tall
	// edge cliff, which is valid but too dark for the distant surface.
	float sampledEdgeBrightness;
	if (sampleIndevSkyBrightness(level, edgeSampleX, edgeSampleZ, sampledEdgeBrightness)) {
		edgeSurfaceBrightness = sampledEdgeBrightness;
		edgeSideBrightness = sampledEdgeBrightness;
	}
	// Keep Floating's layered underlay visible in UWP's vertical range: dirt
	// below the outer sea, with the low cloud layer above both.
	const float groundLevel = floating ? -20.0f : island ? 23.0f : 33.0f;
	const float groundY = groundLevel - cameraY;
	float groundBrightness = floating
		? INDEV_OUTER_UNDERWATER_DIRT_BRIGHTNESS : edgeSurfaceBrightness;
	if (island) {
		float sampledUnderwaterBrightness;
		// The distant dirt plane sits on top of the boundary seabed at Y=22.
		// Sample that actual underwater block, rather than Y=23 (the water
		// above it, whose light can be higher and caused a bright edge mismatch).
		if (sampleIndevBlockBrightness(level, edgeSampleX, (int)groundLevel - 1,
			edgeSampleZ,
			sampledUnderwaterBrightness))
			groundBrightness = sampledUnderwaterBrightness;
	}
	const int grassTexture = (island || floating) ? Tile::dirt->getTexture(1)
		: Tile::grass->getTexture(level, 0, 33, 0, 1);
	const int grassSideTexture = Tile::grass->getTexture(level, 0, 33, 0, 2);
	const int dirtTexture = Tile::dirt->getTexture(2);
	const float u0 = (float)((grassTexture & 15) * 16) / 256.0f;
	const float u1 = (float)((grassTexture & 15) * 16 + 15.99f) / 256.0f;
	const float v0 = (float)((grassTexture >> 4) * 16) / 512.0f;
	const float v1 = (float)((grassTexture >> 4) * 16 + 15.99f) / 512.0f;
	const float sideU0 = (float)((grassSideTexture & 15) * 16) / 256.0f;
	const float sideU1 = (float)((grassSideTexture & 15) * 16 + 15.99f) / 256.0f;
	const float sideV0 = (float)((grassSideTexture >> 4) * 16) / 512.0f;
	const float sideV1 = (float)((grassSideTexture >> 4) * 16 + 15.99f) / 512.0f;
	const float dirtU0 = (float)((dirtTexture & 15) * 16) / 256.0f;
	const float dirtU1 = (float)((dirtTexture & 15) * 16 + 15.99f) / 256.0f;
	const float dirtV0 = (float)((dirtTexture >> 4) * 16) / 512.0f;
	const float dirtV1 = (float)((dirtTexture >> 4) * 16 + 15.99f) / 512.0f;
	const int renderRadius = floating ? 200 : 160;
	const int batchColumns = floating ? 64 : 16;
	if (floating) {
#ifdef USE_VBO
		if (!indevFloatingSurfaceCacheReady)
			buildIndevFloatingSurfaceCache();
		if (indevFloatingSurfaceCacheReady) {
			textures->loadAndBindTexture("terrain.png");
			drawIndevFloatingSurface(indevFloatingGroundMeshes, indevFloatingGroundRenderList,
				cameraX, groundY, cameraZ);
			glColor4f2(1.0f, 1.0f, 1.0f, 1.0f);
			return;
		}
#endif
	}

	// Indev's out-of-bounds ground is a repeating tiled surface. Floating's
	// negative ground level makes the original renderer draw it under the map
	// as well, so only the other presets omit tiles inside the finite map.
	textures->loadAndBindTexture("terrain.png");
	Tesselator& t = Tesselator::instance;
	t.begin();
	t.color(groundBrightness, groundBrightness, groundBrightness, 1.0f);
	int minX = Mth::floor(cameraX) - renderRadius;
	int maxX = Mth::floor(cameraX) + renderRadius;
	int minZ = Mth::floor(cameraZ) - renderRadius;
	int maxZ = Mth::floor(cameraZ) + renderRadius;
	if (minX < -renderRadius) minX = -renderRadius;
	if (maxX > LEVEL_WIDTH + renderRadius) maxX = LEVEL_WIDTH + renderRadius;
	if (minZ < -renderRadius) minZ = -renderRadius;
	if (maxZ > LEVEL_DEPTH + renderRadius) maxZ = LEVEL_DEPTH + renderRadius;
	for (int x = minX; x < maxX; ++x) {
		for (int z = minZ; z < maxZ; ++z) {
			if (!floating && x >= 0 && z >= 0 && x < LEVEL_WIDTH && z < LEVEL_DEPTH)
				continue;
			const float dx = (float)x + 0.5f - cameraX;
			const float dz = (float)z + 0.5f - cameraZ;
			if (dx * dx + dz * dz > renderRadius * renderRadius)
				continue;
			const float x0 = (float)x - cameraX;
			const float x1 = x0 + 1.0f;
			const float z0 = (float)z - cameraZ;
			const float z1 = z0 + 1.0f;
			t.vertexUV(x0, groundY, z1, u0, v1);
			t.vertexUV(x1, groundY, z1, u1, v1);
			t.vertexUV(x1, groundY, z0, u1, v0);
			t.vertexUV(x0, groundY, z0, u0, v0);
		}
		// Flush in small x-slices as well: positions near a world corner can
		// place most of the radius disk outside the map and overflow one batch.
		if ((x - minX + 1) % batchColumns == 0 && x + 1 < maxX) {
			t.endOverrideAndDraw();
			t.begin();
			t.color(groundBrightness, groundBrightness, groundBrightness, 1.0f);
		}
	}
	t.endOverrideAndDraw();
	if (island || floating) {
		glColor4f2(1.0f, 1.0f, 1.0f, 1.0f);
		return;
	}

	// Keep the vertical cliff faces in a separate tessellation batch. Combined
	// with the distant top surface they can exceed Tesselator's fixed vertex
	// buffer, which drops earlier quads and leaves only a small faraway patch.
	t.begin();
	auto drawBoundarySide = [&](float x0, float x1, float z0, float z1, int side) {
		for (int y = 0; y < 33; ++y) {
			const bool grassSide = y == 32;
			const float faceShade = side < 2 ? 0.8f : 0.6f;
			const float brightness = grassSide
				? edgeSurfaceBrightness * faceShade
				: edgeSideBrightness * faceShade;
			t.color(brightness, brightness, brightness, 1.0f);
			const float su0 = grassSide ? sideU0 : dirtU0;
			const float su1 = grassSide ? sideU1 : dirtU1;
			const float sv0 = grassSide ? sideV0 : dirtV0;
			const float sv1 = grassSide ? sideV1 : dirtV1;
			const float y0 = (float)y - cameraY;
			const float y1 = y0 + 1.0f;
			if (side == 0) { // north, faces +Z
				t.vertexUV(x0, y0, z1, su0, sv1); t.vertexUV(x1, y0, z1, su1, sv1);
				t.vertexUV(x1, y1, z1, su1, sv0); t.vertexUV(x0, y1, z1, su0, sv0);
			} else if (side == 1) { // south, faces -Z
				t.vertexUV(x1, y0, z0, su0, sv1); t.vertexUV(x0, y0, z0, su1, sv1);
				t.vertexUV(x0, y1, z0, su1, sv0); t.vertexUV(x1, y1, z0, su0, sv0);
			} else if (side == 2) { // west, faces +X
				t.vertexUV(x1, y0, z0, su0, sv1); t.vertexUV(x1, y1, z0, su0, sv0);
				t.vertexUV(x1, y1, z1, su1, sv0); t.vertexUV(x1, y0, z1, su1, sv1);
			} else { // east, faces -X
				t.vertexUV(x0, y0, z1, su0, sv1); t.vertexUV(x0, y1, z1, su0, sv0);
				t.vertexUV(x0, y1, z0, su1, sv0); t.vertexUV(x0, y0, z0, su1, sv1);
			}
		}
	};
	for (int x = 0; x < LEVEL_WIDTH; ++x) {
		const float dx = (float)x + 0.5f - cameraX;
		float edgeZ = -0.5f - cameraZ;
		if (dx * dx + edgeZ * edgeZ <= renderRadius * renderRadius) {
			const float x0 = (float)x - cameraX, x1 = x0 + 1.0f;
			drawBoundarySide(x0, x1, -1.0f - cameraZ, -cameraZ, 0);
		}
		edgeZ = (float)LEVEL_DEPTH + 0.5f - cameraZ;
		if (dx * dx + edgeZ * edgeZ <= renderRadius * renderRadius) {
			const float x0 = (float)x - cameraX, x1 = x0 + 1.0f;
			drawBoundarySide(x0, x1, (float)LEVEL_DEPTH - cameraZ,
				(float)LEVEL_DEPTH + 1.0f - cameraZ, 1);
		}
	}
	for (int z = 0; z < LEVEL_DEPTH; ++z) {
		const float dz = (float)z + 0.5f - cameraZ;
		float edgeX = -0.5f - cameraX;
		if (edgeX * edgeX + dz * dz <= renderRadius * renderRadius) {
			const float z0 = (float)z - cameraZ, z1 = z0 + 1.0f;
			drawBoundarySide(-1.0f - cameraX, -cameraX, z0, z1, 2);
		}
		edgeX = (float)LEVEL_WIDTH + 0.5f - cameraX;
		if (edgeX * edgeX + dz * dz <= renderRadius * renderRadius) {
			const float z0 = (float)z - cameraZ, z1 = z0 + 1.0f;
			drawBoundarySide((float)LEVEL_WIDTH - cameraX,
				(float)LEVEL_WIDTH + 1.0f - cameraX, z0, z1, 3);
		}
	}
	t.endOverrideAndDraw();
	glColor4f2(1.0f, 1.0f, 1.0f, 1.0f);
}

void LevelRenderer::renderIndevWater(float alpha) {
	const int indevType = level != NULL ? level->getLevelData()->getIndevType() : -1;
	if (!mc->options.fancyGraphics || level == NULL || mc->player == NULL ||
		level->getLevelData()->getWorldType() != WorldType::Indev ||
		(indevType != IndevType::Island && indevType != IndevType::Floating))
		return;

	const float cameraX = mc->player->xOld + (mc->player->x - mc->player->xOld) * alpha;
	const float cameraY = mc->player->yOld + (mc->player->y - mc->player->yOld) * alpha;
	const float cameraZ = mc->player->zOld + (mc->player->z - mc->player->zOld) * alpha;
	float waterBrightness = INDEV_OUTER_WATER_BRIGHTNESS;
	if (indevType == IndevType::Island) {
		int edgeSampleX, edgeSampleZ;
		getNearestIndevBoundarySample(cameraX, cameraZ, edgeSampleX, edgeSampleZ);
		float sampledEdgeBrightness;
		if (sampleIndevSkyBrightness(level, edgeSampleX, edgeSampleZ, sampledEdgeBrightness))
			waterBrightness = sampledEdgeBrightness;
	} else {
		int sampleX = Mth::floor(cameraX);
		int sampleZ = Mth::floor(cameraZ);
		if (sampleX < 0) sampleX = 0;
		else if (sampleX >= LEVEL_WIDTH) sampleX = LEVEL_WIDTH - 1;
		if (sampleZ < 0) sampleZ = 0;
		else if (sampleZ >= LEVEL_DEPTH) sampleZ = LEVEL_DEPTH - 1;
		float sampledSkyBrightness;
		if (sampleIndevSkyBrightness(level, sampleX, sampleZ, sampledSkyBrightness))
			waterBrightness = sampledSkyBrightness;
	}
	// Island fills through block Y=31. Floating's sea is 20 blocks below its
	// former Y=0.91 level, above the matching lowered dirt floor.
	const float waterLevel = indevType == IndevType::Floating ? -19.09f : 31.0f + (8.0f / 9.0f);
	const float waterY = waterLevel - cameraY;
	const int waterTexture = Tile::calmWater->getTexture(1);
	const float u0 = (float)((waterTexture & 15) * 16) / 256.0f;
	const float u1 = (float)((waterTexture & 15) * 16 + 15.99f) / 256.0f;
	const float v0 = (float)((waterTexture >> 4) * 16) / 512.0f;
	const float v1 = (float)((waterTexture >> 4) * 16 + 15.99f) / 512.0f;
	const int renderRadius = indevType == IndevType::Floating ? 200 : 160;
	const int batchColumns = indevType == IndevType::Floating ? 64 : 16;
	int minX = Mth::floor(cameraX) - renderRadius;
	int maxX = Mth::floor(cameraX) + renderRadius;
	int minZ = Mth::floor(cameraZ) - renderRadius;
	int maxZ = Mth::floor(cameraZ) + renderRadius;
	if (minX < -renderRadius) minX = -renderRadius;
	if (maxX > LEVEL_WIDTH + renderRadius) maxX = LEVEL_WIDTH + renderRadius;
	if (minZ < -renderRadius) minZ = -renderRadius;
	if (maxZ > LEVEL_DEPTH + renderRadius) maxZ = LEVEL_DEPTH + renderRadius;

	textures->loadAndBindTexture("terrain.png");
	glEnable2(GL_BLEND);
	glBlendFunc2(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glDepthMask(GL_FALSE);
	if (indevType == IndevType::Floating) {
#ifdef USE_VBO
		if (!indevFloatingSurfaceCacheReady)
			buildIndevFloatingSurfaceCache();
		if (indevFloatingSurfaceCacheReady) {
			drawIndevFloatingSurface(indevFloatingWaterMeshes, indevFloatingWaterRenderList,
				cameraX, waterY, cameraZ, waterBrightness);
			glDepthMask(GL_TRUE);
			glDisable2(GL_BLEND);
			glColor4f2(1.0f, 1.0f, 1.0f, 1.0f);
			return;
		}
#endif
	}
	Tesselator& t = Tesselator::instance;
	t.begin();
	t.color(waterBrightness, waterBrightness, waterBrightness, 1.0f);
	for (int x = minX; x < maxX; ++x) {
		for (int z = minZ; z < maxZ; ++z) {
			if (indevType != IndevType::Floating && x >= 0 && z >= 0 && x < LEVEL_WIDTH && z < LEVEL_DEPTH)
				continue;
			const float dx = (float)x + 0.5f - cameraX;
			const float dz = (float)z + 0.5f - cameraZ;
			if (dx * dx + dz * dz > renderRadius * renderRadius)
				continue;
			const float x0 = (float)x - cameraX, x1 = x0 + 1.0f;
			const float z0 = (float)z - cameraZ, z1 = z0 + 1.0f;
			t.vertexUV(x0, waterY, z1, u0, v1);
			t.vertexUV(x1, waterY, z1, u1, v1);
			t.vertexUV(x1, waterY, z0, u1, v0);
			t.vertexUV(x0, waterY, z0, u0, v0);
		}
		if ((x - minX + 1) % batchColumns == 0 && x + 1 < maxX) {
			t.endOverrideAndDraw();
			t.begin();
			t.color(waterBrightness, waterBrightness, waterBrightness, 1.0f);
		}
	}
	t.endOverrideAndDraw();
	glDepthMask(GL_TRUE);
	glDisable2(GL_BLEND);
	glColor4f2(1.0f, 1.0f, 1.0f, 1.0f);
}


void LevelRenderer::renderBetaClouds(float alpha) {
	// Ported from Beta 1.7.3 RenderGlobal.renderCloudsFancy.  The important
	// detail is that UV coordinates are in the unscaled 8x8 cloud grid, while
	// positions are scaled to 12 world units.  Using world coordinates as UVs
	// was the source of the stretched/repeated cloud artefacts.
	glEnable2(GL_TEXTURE_2D);
	glDisable(GL_CULL_FACE);
	textures->loadAndBindTexture("environment/clouds.png");
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	Vec3 cc = level->getCloudColor(alpha);
	float time = ticks + alpha;
	float xo = (mc->player->xo + (mc->player->x - mc->player->xo) * alpha + time * 0.03f) / 12.0f;
	float zo = (mc->player->zo + (mc->player->z - mc->player->zo) * alpha) / 12.0f + 0.33f;
	const int worldType = level->getLevelData()->getWorldType();
	const bool indevFloating = worldType == WorldType::Indev &&
		level->getLevelData()->getIndevType() == IndevType::Floating;
	const float cloudHeight = worldType == WorldType::Sky ? 9.0f : (indevFloating ? -16.0f : 108.0f);
	const float cloudY = cloudHeight - (mc->player->yOld + (mc->player->y - mc->player->yOld) * alpha) + 0.33f;
	const float uv = 1.0f / 256.0f, tile = 8.0f, scale = 12.0f;
	float uOffset = (float)Mth::floor(xo) * uv;
	float vOffset = (float)Mth::floor(zo) * uv;
	float xFraction = xo - Mth::floor(xo);
	float zFraction = zo - Mth::floor(zo);
	Tesselator& t = Tesselator::instance;
	for (int pass = 0; pass < 2; ++pass) {
		glColorMask(pass != 0, pass != 0, pass != 0, pass != 0);
	for (int gx = -2; gx <= 3; ++gx) for (int gz = -2; gz <= 3; ++gz) {
		const float height = 4.0f;
		float gridX = gx * tile, gridZ = gz * tile;
		float x0 = (gridX - xFraction) * scale, z0 = (gridZ - zFraction) * scale;
		float x1 = x0 + tile * scale, z1 = z0 + tile * scale;
		float u0 = gridX * uv + uOffset, v0 = gridZ * uv + vOffset;
		float u1 = (gridX + tile) * uv + uOffset, v1 = (gridZ + tile) * uv + vOffset;
		t.begin();
		if (cloudY > -height - 1.0f) {
			t.color((float)cc.x * 0.7f, (float)cc.y * 0.7f, (float)cc.z * 0.7f, 0.8f);
			t.vertexUV(x0,cloudY,z1,u0,v1); t.vertexUV(x1,cloudY,z1,u1,v1); t.vertexUV(x1,cloudY,z0,u1,v0); t.vertexUV(x0,cloudY,z0,u0,v0);
		}
		if (cloudY <= height + 1.0f) {
			t.color((float)cc.x, (float)cc.y, (float)cc.z, 0.8f);
			t.vertexUV(x0,cloudY+height,z1,u0,v1); t.vertexUV(x1,cloudY+height,z1,u1,v1); t.vertexUV(x1,cloudY+height,z0,u1,v0); t.vertexUV(x0,cloudY+height,z0,u0,v0);
		}
		// Reference port's per-unit vertical faces.  The depth-only first pass
		// resolves transparent cloud ordering before the colour pass.
		t.color((float)cc.x * 0.8f, (float)cc.y * 0.8f, (float)cc.z * 0.8f, 0.8f);
		if (gx > -1) for (int i = 0; i < 8; ++i) { float x = x0 + i * scale, u = (gridX+i+0.5f)*uv+uOffset;
			t.vertexUV(x,cloudY,z1,u,v1); t.vertexUV(x,cloudY+height,z1,u,v1); t.vertexUV(x,cloudY+height,z0,u,v0); t.vertexUV(x,cloudY,z0,u,v0); }
		if (gx <= 1) for (int i = 0; i < 8; ++i) { float x = x0 + (i+1)*scale - 1.0f/1024.0f, u = (gridX+i+0.5f)*uv+uOffset;
			t.vertexUV(x,cloudY,z1,u,v1); t.vertexUV(x,cloudY+height,z1,u,v1); t.vertexUV(x,cloudY+height,z0,u,v0); t.vertexUV(x,cloudY,z0,u,v0); }
		t.color((float)cc.x * 0.8f, (float)cc.y * 0.8f, (float)cc.z * 0.8f, 0.8f);
		if (gz > -1) for (int i = 0; i < 8; ++i) { float z = z0+i*scale, v=(gridZ+i+0.5f)*uv+vOffset;
			t.vertexUV(x0,cloudY+height,z,u0,v); t.vertexUV(x1,cloudY+height,z,u1,v); t.vertexUV(x1,cloudY,z,u1,v); t.vertexUV(x0,cloudY,z,u0,v); }
		if (gz <= 1) for (int i = 0; i < 8; ++i) { float z = z0+(i+1)*scale-1.0f/1024.0f, v=(gridZ+i+0.5f)*uv+vOffset;
			t.vertexUV(x0,cloudY+height,z,u0,v); t.vertexUV(x1,cloudY+height,z,u1,v); t.vertexUV(x1,cloudY,z,u1,v); t.vertexUV(x0,cloudY,z,u0,v); }
		t.endOverrideAndDraw();
	}
	}
	glColorMask(true, true, true, true);
	glColor4f(1, 1, 1, 1);
	glDisable(GL_BLEND);
	glEnable(GL_CULL_FACE);
}

bool LevelRenderer::isSnowWeatherActive(Mob* player) const {
	if (level == NULL || player == NULL) return false;
	return level->getBiome(Mth::floor(player->x), Mth::floor(player->z)) == Biome::winter;
}

void LevelRenderer::renderSnowWeather(Mob* player, float alpha) {
	if (!mc->options.fancyGraphics || !isSnowWeatherActive(player)) return;

	// This is the direct snow-screen pass from Alpha's EntityRenderer, not a
	// particle pass. Keep the radius tied to Fancy Graphics like Alpha did.
	const int radius = 10;
	const int playerX = Mth::floor(player->x);
	const int playerY = Mth::floor(player->y);
	const int playerZ = Mth::floor(player->z);
	const float cameraX = player->xOld + (player->x - player->xOld) * alpha;
	const float cameraY = player->yOld + (player->y - player->yOld) * alpha;
	const float cameraZ = player->zOld + (player->z - player->zOld) * alpha;

	glEnable2(GL_TEXTURE_2D);
	glDisable2(GL_CULL_FACE);
	glEnable2(GL_BLEND);
	glBlendFunc2(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glEnable2(GL_DEPTH_TEST);
	glDepthMask(GL_FALSE);
	glDisable2(GL_ALPHA_TEST);
	textures->loadAndBindTexture("environment/snow.png");

	Tesselator& t = Tesselator::instance;
	t.begin();
	Random snowRandom;
	const float textureScale = 2.0f;
	const float time = (float)ticks + alpha;
	const float vTime = ((float)(ticks & 0x1ff) + alpha) / 512.0f;

	for (int x = playerX - radius; x <= playerX + radius; ++x) {
		for (int z = playerZ - radius; z <= playerZ + radius; ++z) {
			if (level->getBiome(x, z) != Biome::winter) continue;
			if (!level->hasChunk(x >> 4, z >> 4)) continue;

			int top = level->getHeightmap(x, z);
			if (top < 0) top = 0;
			if (top > Level::DEPTH) top = Level::DEPTH;

			int y0 = playerY - radius;
			int y1 = playerY + radius;
			if (y0 < top) y0 = top;
			if (y1 < top) y1 = top;
			if (y0 == y1) continue;

			// Keep the same per-column deterministic pattern and animation
			// formula as Alpha 1.1.2_01's func_913_h().
			const long long seed =
				(long long)x * x * 3121LL +
				(long long)x * 0x2b24abbLL +
				(long long)z * z * 0x66397LL +
				(long long)z * 13761LL;
			snowRandom.setSeed((long)seed);
			const float uOffset = snowRandom.nextFloat()
				+ time * 0.01f * snowRandom.nextGaussian();
			const float vOffset = snowRandom.nextFloat()
				+ time * snowRandom.nextGaussian() * 0.001f;

			const float dx = (float)x + 0.5f - player->x;
			const float dz = (float)z + 0.5f - player->z;
			const float distance = Mth::sqrt(dx * dx + dz * dz)
				/ (float)radius;
			float opacity = (1.0f - distance * distance) * 0.7f;
			if (opacity <= 0.0f) continue;
			if (opacity > 0.7f) opacity = 0.7f;

			const float brightness = level->getBrightness(x, 128, z);
			t.color(brightness, brightness, brightness, opacity);

			const float x0 = (float)x - cameraX;
			const float x1 = x0 + 1.0f;
			const float z0 = (float)z - cameraZ;
			const float z1 = z0 + 1.0f;
			const float bottom = (float)y0 - cameraY;
			const float topY = (float)y1 - cameraY;
			const float v0 = ((float)y0 * textureScale) / 8.0f
				+ vTime * textureScale + vOffset;
			const float v1 = ((float)y1 * textureScale) / 8.0f
				+ vTime * textureScale + vOffset;

			// Two crossed planes reproduce Alpha's 8-vertex snow column.
			t.vertexUV(x0, bottom, z0, uOffset, v0);
			t.vertexUV(x1, bottom, z1, textureScale + uOffset, v0);
			t.vertexUV(x1, topY, z1, textureScale + uOffset, v1);
			t.vertexUV(x0, topY, z0, uOffset, v1);

			t.vertexUV(x0, bottom, z1, uOffset, v0);
			t.vertexUV(x1, bottom, z0, textureScale + uOffset, v0);
			t.vertexUV(x1, topY, z0, textureScale + uOffset, v1);
			t.vertexUV(x0, topY, z1, uOffset, v1);
		}
	}
	t.endOverrideAndDraw();

	// Restore the state expected by the subsequent selection/cloud/hand passes.
	glColor4f2(1, 1, 1, 1);
	glDepthMask(GL_TRUE);
	glDisable2(GL_BLEND);
	glEnable2(GL_CULL_FACE);
	glEnable2(GL_ALPHA_TEST);
}

void LevelRenderer::playSound(const std::string& name, float x, float y, float z, float volume, float pitch) {
	// @todo: deny sounds here if sound is off (rather than waiting 'til SoundEngine)
	float dd = 16;

    if (volume > 1) dd *= volume;
    if (mc->cameraTargetPlayer->distanceToSqr(x, y, z) < dd * dd) {
        mc->soundEngine->play(name, x, y, z, volume, pitch);
    }
}

void LevelRenderer::addParticle(const std::string& name, float x, float y, float z, float xa, float ya, float za, int data) {

	float xd = mc->cameraTargetPlayer->x - x;
    float yd = mc->cameraTargetPlayer->y - y;
    float zd = mc->cameraTargetPlayer->z - z;
	float distanceSquared = xd * xd + yd * yd + zd * zd;

	//Particle* p = NULL;
	//if (name == "hugeexplosion") p = new HugeExplosionSeedParticle(level, x, y, z, xa, ya, za);
	//else if (name == "largeexplode") p = new HugeExplosionParticle(textures, level, x, y, z, xa, ya, za);

	//if (p) {
	//	if (distanceSquared < 32 * 32) {
	//		mc->particleEngine->add(p);
	//	} else { delete p; }
	//	return;
	//}

    const float particleDistance = 16;
    if (distanceSquared > particleDistance * particleDistance) return;

	//static Stopwatch sw;
	//sw.start();

    if (name == "bubble") mc->particleEngine->add(new BubbleParticle(level, x, y, z, xa, ya, za));
	else if (name == "crit") mc->particleEngine->add(new CritParticle2(level, x, y, z, xa, ya, za));
	else if (name == "smoke") mc->particleEngine->add(new SmokeParticle(level, x, y, z, xa, ya, za));
    //else if (name == "note") mc->particleEngine->add(new NoteParticle(level, x, y, z, xa, ya, za));
    else if (name == "explode") mc->particleEngine->add(new ExplodeParticle(level, x, y, z, xa, ya, za));
    else if (name == "flame") mc->particleEngine->add(new FlameParticle(level, x, y, z, xa, ya, za));
    else if (name == "lava") mc->particleEngine->add(new LavaParticle(level, x, y, z));
    //else if (name == "splash") mc->particleEngine->add(new SplashParticle(level, x, y, z, xa, ya, za));
	else if (name == "largesmoke") mc->particleEngine->add(new SmokeParticle(level, x, y, z, xa, ya, za, 2.5f));
    else if (name == "reddust") mc->particleEngine->add(new RedDustParticle(level, x, y, z, xa, ya, za));
	else if (name == "iconcrack") mc->particleEngine->add(new BreakingItemParticle(level, x, y, z, xa, ya, za, Item::items[data]));
	else if (name == "snowballpoof") mc->particleEngine->add(new BreakingItemParticle(level, x, y, z, Item::snowBall));
    //else if (name == "snowballpoof") mc->particleEngine->add(new BreakingItemParticle(level, x, y, z, Item::snowBall));
    //else if (name == "slime") mc->particleEngine->add(new BreakingItemParticle(level, x, y, z, Item::slimeBall));
    //else if (name == "heart") mc->particleEngine->add(new HeartParticle(level, x, y, z, xa, ya, za));

	//sw.stop();
	//sw.printEvery(50, "add-particle-string");
}

/*
void LevelRenderer::addParticle(ParticleType::Id name, float x, float y, float z, float xa, float ya, float za, int data) {
	float xd = mc->cameraTargetPlayer->x - x;
	float yd = mc->cameraTargetPlayer->y - y;
	float zd = mc->cameraTargetPlayer->z - z;

	const float particleDistance = 16;
	if (xd * xd + yd * yd + zd * zd > particleDistance * particleDistance) return;

	//static Stopwatch sw;
	//sw.start();

	//Particle* p = NULL;

	if (name == ParticleType::bubble)		mc->particleEngine->add( new BubbleParticle(level, x, y, z, xa, ya, za) );
	else if (name == ParticleType::crit)		mc->particleEngine->add(new CritParticle2(level, x, y, z, xa, ya, za) );
	else if (name == ParticleType::smoke)		mc->particleEngine->add(new SmokeParticle(level, x, y, z, xa, ya, za) );
	else if (name == ParticleType::explode)		mc->particleEngine->add( new ExplodeParticle(level, x, y, z, xa, ya, za) );
	else if (name == ParticleType::flame)		mc->particleEngine->add( new FlameParticle(level, x, y, z, xa, ya, za) );
	else if (name == ParticleType::lava)		mc->particleEngine->add( new LavaParticle(level, x, y, z) );
	else if (name == ParticleType::largesmoke)	mc->particleEngine->add( new SmokeParticle(level, x, y, z, xa, ya, za, 2.5f) );
	else if (name == ParticleType::reddust)		mc->particleEngine->add( new RedDustParticle(level, x, y, z, xa, ya, za) );
	else if (name == ParticleType::iconcrack)	mc->particleEngine->add( new BreakingItemParticle(level, x, y, z, xa, ya, za, Item::items[data]) );

	//switch (name) {
	//	case ParticleType::bubble:		p = new BubbleParticle(level, x, y, z, xa, ya, za); break;
	//	case ParticleType::crit:		p = new CritParticle2(level, x, y, z, xa, ya, za); break;
	//	case ParticleType::smoke:		p = new SmokeParticle(level, x, y, z, xa, ya, za); break;
	//	//case ParticleType::note: p = new NoteParticle(level, x, y, z, xa, ya, za); break;
	//	case ParticleType::explode:		p = new ExplodeParticle(level, x, y, z, xa, ya, za); break;
	//	case ParticleType::flame:		p = new FlameParticle(level, x, y, z, xa, ya, za); break;
	//	case ParticleType::lava:		p = new LavaParticle(level, x, y, z); break;
	//	//case ParticleType::splash: p = new SplashParticle(level, x, y, z, xa, ya, za); break;
	//	case ParticleType::largesmoke:	p = new SmokeParticle(level, x, y, z, xa, ya, za, 2.5f); break;
	//	case ParticleType::reddust:		p = new RedDustParticle(level, x, y, z, xa, ya, za); break;
	//	case ParticleType::iconcrack:	p = new BreakingItemParticle(level, x, y, z, xa, ya, za, Item::items[data]); break;
	//	//case ParticleType::snowballpoof: p = new BreakingItemParticle(level, x, y, z, Item::snowBall); break;
	//	//case ParticleType::slime: p = new BreakingItemParticle(level, x, y, z, Item::slimeBall); break;
	//	//case ParticleType::heart: p = new HeartParticle(level, x, y, z, xa, ya, za); break;
	//	default:
	//		LOGW("Couldn't find particle of type: %d\n", name);
	//		break;
	//}
	//if (p) {
	//	mc->particleEngine->add(p);
	//}

	//sw.stop();
	//sw.printEvery(50, "add-particle-enum");
}
*/

void LevelRenderer::renderHitSelect( Player* player, const HitResult& h, int mode, /*ItemInstance*/void* inventoryItem, float a )
{
	//if (h.type == TILE) LOGI("type: %s @ (%d, %d, %d)\n", Tile::tiles[level->getTile(h.x, h.y, h.z)]->getDescriptionId().c_str(), h.x, h.y, h.z);

	if (mode == 0) {

		Tesselator& t = Tesselator::instance;
		glEnable2(GL_BLEND);
		glDisable2(GL_TEXTURE_2D);
		glBlendFunc2(GL_SRC_ALPHA, GL_ONE);
		glBlendFunc2(GL_DST_COLOR, GL_SRC_COLOR);
		glEnable2(GL_DEPTH_TEST);

		textures->loadAndBindTexture("terrain.png");
		
		int tileId = level->getTile(h.x, h.y, h.z);
		Tile* tile = tileId > 0 ? Tile::tiles[tileId] : NULL;
		glDisable2(GL_ALPHA_TEST);

		//LOGI("block: %d - %d (%s)\n", tileId, level->getData(h.x, h.y, h.z), tile==NULL?"null" : tile->getDescriptionId().c_str() );

		const float br = 0.65f;
		glColor4f2(br * 1.0f, br * 1.0f, br * 1.0f, br * 1.0f);
		glPushMatrix2();

		//glPolygonOffset(-.3f, -.3f);
		glPolygonOffset(-1.f, -1.f); //Implementation dependent units
		glEnable2(GL_POLYGON_OFFSET_FILL);
		float xo = player->xOld + (player->x - player->xOld) * a;
		float yo = player->yOld + (player->y - player->yOld) * a;
		float zo = player->zOld + (player->z - player->zOld) * a;

		t.begin();
		t.offset(-xo, -yo, -zo);
		t.noColor();

		if (tile == NULL) tile = Tile::rock;
		tileRenderer->tesselateInWorld(tile, h.x, h.y, h.z);

		t.draw();
		t.offset(0, 0, 0);
		glPolygonOffset(0.0f, 0.0f);

		glDisable2(GL_POLYGON_OFFSET_FILL);
		glEnable2(GL_TEXTURE_2D);

		glDepthMask(true);
		glPopMatrix2();

		glEnable2(GL_ALPHA_TEST);
		glDisable2(GL_BLEND);
	}
}

void LevelRenderer::onGraphicsReset()
{
	#ifdef USE_VBO
	indevFloatingGroundMeshes.clear();
	indevFloatingWaterMeshes.clear();
	indevFloatingGroundRenderList.clear();
	indevFloatingWaterRenderList.clear();
	indevFloatingSurfaceCacheReady = false;
	#endif
#if defined(OPENGL_ES) || defined(MACOS) || defined(LINUX)
	generateSky();
#endif

	// Get new buffers
#ifdef USE_VBO
	glGenBuffers2(numListsOrBuffers, chunkBuffers);
#else
	chunkLists = glGenLists(numListsOrBuffers);
#endif

	// Rebuild
	allChanged();
}

void LevelRenderer::entityAdded( Entity* entity )
{
	if (!entity->isPlayer())
		return;

	// Hack to (hopefully) get the players to show
	EntityRenderDispatcher::getInstance()->onGraphicsReset();
}

int _t_keepPic = -1;

void LevelRenderer::takePicture( TripodCamera* cam, Entity* entity )
{
	// Push old values
	Mob* oldCameraEntity = mc->cameraTargetPlayer;
	bool hideGui = mc->options.hideGui;
	int thirdPersonMode = mc->options.thirdPersonViewMode;

	// @huge @attn: This is highly illegal, super temp!
	mc->cameraTargetPlayer = (Mob*)cam;
	mc->options.hideGui = true;
	mc->options.setThirdPersonViewMode(Options::THIRD_PERSON_FIRST);

	mc->gameRenderer->renderLevel(0);

	// Pop values back
	mc->cameraTargetPlayer = oldCameraEntity;
	mc->options.hideGui = hideGui;
	mc->options.setThirdPersonViewMode(thirdPersonMode);

	_t_keepPic = -1;

	// Save image
	static char filename[256];
	sprintf(filename, "%s/games/com.mojang/img_%.4d.jpg", mc->externalStoragePath.c_str(), getTimeMs());

	mc->platform()->saveScreenshot(filename, mc->width, mc->height);
}

void LevelRenderer::levelEvent(Player* player, int type, int x, int y, int z, int data) {
	switch (type) {    
	case LevelEvent::SOUND_OPEN_DOOR:
        if (Mth::random() < 0.5f) {
            level->playSound(x + 0.5f, y + 0.5f, z + 0.5f, "random.door_open", 1, level->random.nextFloat() * 0.1f + 0.9f);
        } else {
            level->playSound(x + 0.5f, y + 0.5f, z + 0.5f, "random.door_close", 1, level->random.nextFloat() * 0.1f + 0.9f);
        }
        break;
	}
}
