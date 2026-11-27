// Fog: how much of the fog's colour there is between the camera and a point in the world, from 0 (clear) to 1 (all fog). Include after frame.glsl. Must give what Fog in the public header
// says (the tests of the pictures check it): exp(-(density * (distance - start))^2) of the thing's own colour is left, with the density thinned by the height at the middle of the way.

float fogAmount(vec3 world) {
    float density = frame.fogParams.x;
    if (density <= 0.0) return 0.0;
    vec3 camera = frame.cameraPosition.xyz;
    float distance = length(world - camera);
    float height = max(0.5 * (camera.y + world.y), 0.0);
    float thin = density * exp(-frame.fogParams.z * height);
    float reach = thin * max(distance - frame.fogParams.y, 0.0);
    return 1.0 - exp(-reach * reach);
}
