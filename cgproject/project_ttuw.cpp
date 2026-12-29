#include "lab2/common.hpp"
#include "lab2/ray_geometry.hpp"
#include "lab2/gltf_model.hpp"
#include "lab2/vegetation.hpp"
#include "lab2/ponds.hpp"
#include "lab2/raytraced_shadows.hpp"
#include "lab2/scene_rendering.hpp"
#include "lab2/post_processing.hpp"

static void updateCameraFront() {
	const float yaw = glm::radians(cameraYaw);
	const float pitch = glm::radians(cameraPitch);
	cameraFront = glm::normalize(glm::vec3(
		cos(yaw) * cos(pitch),
		sin(pitch),
		sin(yaw) * cos(pitch)));
}

int main(void)
{
	// Initialise GLFW
	if (!glfwInit())
	{
		std::cerr << "Failed to initialize GLFW." << std::endl;
		return -1;
	}

	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE); // For MacOS
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

	// Open a window and create its OpenGL context
	window = glfwCreateWindow(1024, 768, "Tracing the Unbounded World", NULL, NULL);
	if (window == NULL)
	{
		std::cerr << "Failed to open a GLFW window." << std::endl;
		glfwTerminate();
		return -1;
	}
	glfwMakeContextCurrent(window);

	// Ensure we can capture the escape key being pressed below
	glfwSetInputMode(window, GLFW_STICKY_KEYS, GL_TRUE);
	glfwSetKeyCallback(window, key_callback);
	glfwSetCursorPosCallback(window, mouse_callback);
	glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

	// Load OpenGL functions, gladLoadGL returns the loaded version, 0 on error.
	int version = gladLoadGL(glfwGetProcAddress);
	if (version == 0)
	{
		std::cerr << "Failed to initialize OpenGL context." << std::endl;
		return -1;
	}
	initializeAnisotropicFiltering();
	int framebufferWidth = 0;
	int framebufferHeight = 0;
	glfwGetFramebufferSize(window, &framebufferWidth, &framebufferHeight);
	glViewport(0, 0, framebufferWidth, framebufferHeight);

	// Background
	glClearColor(0.2f, 0.2f, 0.25f, 0.0f);

	glEnable(GL_DEPTH_TEST);
	glEnable(GL_CULL_FACE);

	Skybox skybox;
	const std::string skyTexture = assetPath("texture/desert.png");
	skybox.initializeSkybox(skyTexture.c_str());

	const std::string sandDiffuse = assetPath("texture/sand_03_diff_4k.jpg");
	const std::string sandNormal = assetPath("texture/sand_03_nor_gl_4k.exr");
	const std::string sandRoughness = assetPath("texture/sand_03_rough_4k.exr");
	const std::string sandDisplacement = assetPath("texture/sand_03_disp_4k.png");
	GroundPlane ground;
	if (!ground.initialize(sandDiffuse.c_str(), sandNormal.c_str(),
		sandRoughness.c_str(), sandDisplacement.c_str(), skybox.textureID)) {
		skybox.cleanup();
		glfwTerminate();
		return -1;
	}
	VegetationWorld vegetation;
	if (!vegetation.initialize()) {
		ground.cleanup();
		skybox.cleanup();
		glfwTerminate();
		return -1;
	}
	ShadowMap shadowMap;
	if (!shadowMap.initialize()) {
		vegetation.cleanup();
		ground.cleanup();
		skybox.cleanup();
		glfwTerminate();
		return -1;
	}
	AnimatedCharacter character;
	if (!character.initialize(
		assetPath("model/westerncharacter/westerncharacter.glb"),
		"goofy_run")) {
		character.cleanup();
		shadowMap.cleanup();
		vegetation.cleanup();
		ground.cleanup();
		skybox.cleanup();
		glfwTerminate();
		return -1;
	}
	PostProcessing postProcessing;
	if (!postProcessing.initialize(framebufferWidth, framebufferHeight)) {
		postProcessing.cleanup();
		character.cleanup();
		shadowMap.cleanup();
		vegetation.cleanup();
		ground.cleanup();
		skybox.cleanup();
		glfwTerminate();
		return -1;
	}
	PondWorld ponds;
	if (!ponds.initialize(skybox)) {
		ponds.cleanup();
		postProcessing.cleanup();
		character.cleanup();
		shadowMap.cleanup();
		vegetation.cleanup();
		ground.cleanup();
		skybox.cleanup();
		glfwTerminate();
		return -1;
	}
	RaytracedShadowPass raytracedShadows;
	if (!raytracedShadows.initialize(framebufferWidth, framebufferHeight)) {
		raytracedShadows.cleanup();
		ponds.cleanup();
		postProcessing.cleanup();
		character.cleanup();
		shadowMap.cleanup();
		vegetation.cleanup();
		ground.cleanup();
		skybox.cleanup();
		glfwTerminate();
		return -1;
	}

	glm::mat4 projectionMatrix = glm::perspective(
		glm::radians(60.0f),
		static_cast<float>(framebufferWidth) / framebufferHeight,
		0.5f, 10000.0f);
	const glm::vec3 characterSpawnPosition(0.0f, -9.95f, -180.0f);
	const float characterPathRadius = 100.0f;
	const float characterPathAngularSpeed = 0.2f;
	const glm::vec2 characterPathCenter(-100.0f, -45.0f);
	float characterPathAngle = 0.0f;
	glm::vec3 characterPosition(0.0f, -9.95f, -45.0f);
	bool wasCharacterChasing = false;
	double previousTime = glfwGetTime();
	double characterAnimationTime = 0.0;
	double fpsElapsed = 0.0;
	unsigned long frames = 0;

	while (!glfwWindowShouldClose(window)) {
		const double currentTime = glfwGetTime();
		const float deltaTime = static_cast<float>(currentTime - previousTime);
		previousTime = currentTime;
		characterAnimationTime += deltaTime;
		character.update(static_cast<float>(characterAnimationTime));

		glm::vec3 forward(cameraFront.x, 0.0f, cameraFront.z);
		if (glm::length(forward) > 0.0f)
			forward = glm::normalize(forward);
		const glm::vec3 right = glm::normalize(glm::cross(forward, worldUp));
		glm::vec3 movement(0.0f);
		if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) movement += forward;
		if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) movement -= forward;
		if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) movement += right;
		if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) movement -= right;
		if (glm::length(movement) > 0.0f)
			cameraPosition += glm::normalize(movement) * walkingSpeed * deltaTime;

		if (characterChaseMode != wasCharacterChasing) {
			if (characterChaseMode)
				characterPosition = characterSpawnPosition;
			wasCharacterChasing = characterChaseMode;
		}

		characterPathAngle = std::fmod(
			characterPathAngle + characterPathAngularSpeed * deltaTime,
			6.28318530718f);
		float characterYaw = -characterPathAngle;
		if (characterChaseMode) {
			glm::vec3 toPlayer(
				cameraPosition.x - characterPosition.x,
				0.0f,
				cameraPosition.z - characterPosition.z);
			const float distanceToPlayer = glm::length(toPlayer);
			const float characterStopDistance = 2.0f;
			const float characterChaseSpeed = 45.0f;
			if (distanceToPlayer > characterStopDistance) {
				toPlayer = glm::normalize(toPlayer);
				const float chaseStep = std::min(
					characterChaseSpeed * deltaTime,
					distanceToPlayer - characterStopDistance);
				characterPosition += toPlayer * chaseStep;
			}
			characterYaw = std::atan2(toPlayer.x, toPlayer.z);
		} else {
			characterPosition = glm::vec3(
				characterPathCenter.x +
					characterPathRadius * std::cos(characterPathAngle),
				-9.95f,
				characterPathCenter.y +
					characterPathRadius * std::sin(characterPathAngle));
		}

		glm::mat4 characterTransform(1.0f);
		characterTransform = glm::translate(characterTransform, characterPosition);
		characterTransform = glm::rotate(characterTransform,
			characterYaw,
			glm::vec3(0.0f, 1.0f, 0.0f));
		characterTransform = glm::scale(characterTransform, glm::vec3(10.0f));

		const glm::mat4 viewMatrix = glm::lookAt(
			cameraPosition, cameraPosition + cameraFront, worldUp);
		const glm::mat4 viewProjection = projectionMatrix * viewMatrix;
		vegetation.update(cameraPosition);

		const glm::vec3 lightPosition = shadowMap.lightPosition(cameraPosition);
		const glm::mat4 nearLightSpaceMatrix =
			shadowMap.lightSpaceMatrix(
				cameraPosition, ShadowMap::nearHalfExtent);
		const glm::mat4 farLightSpaceMatrix =
			shadowMap.lightSpaceMatrix(
				cameraPosition, ShadowMap::farHalfExtent);

		shadowMap.begin(shadowMap.nearDepthTextureID);
		ground.renderDepth(nearLightSpaceMatrix, cameraPosition,
			shadowMap.depthProgramID, shadowMap.depthMvpMatrixID);
		vegetation.renderDepth(nearLightSpaceMatrix, cameraPosition,
			shadowMap.depthProgramID, shadowMap.depthMvpMatrixID);
		character.renderDepth(nearLightSpaceMatrix, characterTransform);
		shadowMap.begin(shadowMap.farDepthTextureID);
		ground.renderDepth(farLightSpaceMatrix, cameraPosition,
			shadowMap.depthProgramID, shadowMap.depthMvpMatrixID);
		vegetation.renderDepth(farLightSpaceMatrix, cameraPosition,
			shadowMap.depthProgramID, shadowMap.depthMvpMatrixID);
		character.renderDepth(farLightSpaceMatrix, characterTransform);
		shadowMap.end(framebufferWidth, framebufferHeight);

		postProcessing.beginScene();
		skybox.position = cameraPosition + glm::vec3(0.0f, 20.0f, 0.0f);
		glDepthMask(GL_FALSE);
		glDisable(GL_CULL_FACE);
		skybox.render(viewProjection);
		glEnable(GL_CULL_FACE);
		glDepthMask(GL_TRUE);
		ground.render(viewProjection, cameraPosition, cameraFront,
			nearLightSpaceMatrix,
			farLightSpaceMatrix, shadowMap.nearDepthTextureID,
			shadowMap.farDepthTextureID, lightPosition, sceneLightIntensity);
		vegetation.render(viewProjection, cameraPosition, cameraFront,
			nearLightSpaceMatrix,
			farLightSpaceMatrix, shadowMap.nearDepthTextureID,
			shadowMap.farDepthTextureID, lightPosition, sceneLightIntensity);
		character.render(viewProjection, characterTransform,
			nearLightSpaceMatrix, farLightSpaceMatrix, cameraPosition,
			cameraFront,
			shadowMap.nearDepthTextureID, shadowMap.farDepthTextureID,
			lightPosition, sceneLightIntensity);
		ponds.render(softwarePondMode, viewProjection, projectionMatrix,
			viewMatrix, cameraPosition, cameraFront, vegetation, character,
			characterTransform);
		if (!raytracedShadows.update(softwarePondMode,
			postProcessing.sceneDepthTextureID, projectionMatrix, viewMatrix,
			lightPosition, vegetation, character, characterTransform))
			glfwSetWindowShouldClose(window, GL_TRUE);
		postProcessing.render(projectionMatrix,
			raytracedShadows.shadowTextureID);

		++frames;
		fpsElapsed += deltaTime;
		if (fpsElapsed >= 1.0) {
			std::ostringstream title;
			title << "Tracing the Unbounded World | FPS: " << std::fixed
				<< std::setprecision(1)
				<< frames / fpsElapsed << " | Pond + soft shadows: "
				<< (softwarePondMode ? "ON" : "OFF") << " (P toggles)";
			title << " | Character: "
				<< (characterChaseMode ? "chasing" : "circular")
				<< " (C toggles)";
			glfwSetWindowTitle(window, title.str().c_str());
			frames = 0;
			fpsElapsed = 0.0;
		}

		glfwSwapBuffers(window);
		glfwPollEvents();
	}

	ponds.cleanup();
	raytracedShadows.cleanup();
	postProcessing.cleanup();
	shadowMap.cleanup();
	character.cleanup();
	vegetation.cleanup();
	ground.cleanup();
	skybox.cleanup();

	// Close OpenGL window and terminate GLFW
	glfwTerminate();

	return 0;
}

// Is called whenever a key is pressed/released via GLFW
void key_callback(GLFWwindow *window, int key, int scancode, int action, int mode)
{
	if (key == GLFW_KEY_C && action == GLFW_PRESS) {
		characterChaseMode = !characterChaseMode;
		std::cout << "Character "
			<< (characterChaseMode ? "chasing the player" : "following circular path")
			<< std::endl;
	}

	if (key == GLFW_KEY_P && action == GLFW_PRESS) {
		softwarePondMode = !softwarePondMode;
		std::cout << "Ray-traced ponds and soft shadows "
			<< (softwarePondMode ? "enabled" : "disabled") << std::endl;
	}

	if (key == GLFW_KEY_R && action == GLFW_PRESS) {
		cameraPosition = glm::vec3(0.0f, 2.0f, 0.0f);
		cameraYaw = -90.0f;
		cameraPitch = 0.0f;
		firstMouse = true;
		updateCameraFront();
	}

	if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
		glfwSetWindowShouldClose(window, GL_TRUE);
}

void mouse_callback(GLFWwindow *window, double xpos, double ypos)
{
	if (firstMouse) {
		lastMouseX = xpos;
		lastMouseY = ypos;
		firstMouse = false;
		return;
	}

	const float xOffset = static_cast<float>(xpos - lastMouseX);
	const float yOffset = static_cast<float>(lastMouseY - ypos);
	lastMouseX = xpos;
	lastMouseY = ypos;

	cameraYaw += xOffset * mouseSensitivity;
	cameraPitch += yOffset * mouseSensitivity;
	cameraPitch = glm::clamp(cameraPitch, -89.0f, 89.0f);
	updateCameraFront();
}
