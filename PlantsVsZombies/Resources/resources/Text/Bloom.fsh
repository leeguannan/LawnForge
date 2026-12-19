// Hit-flash fragment shader used by Zombies::getHighLight() / Plants::setPlantHurtBlink().
// Pairs with cocos2d-x's ccPositionTextureColor_noMVP_vert and the engine-provided
// CC_Texture0 sampler. `intensity` is driven at runtime: positive values brighten the
// sprite toward white, negative values darken it, and 0 leaves the sprite untouched.
#ifdef GL_ES
precision mediump float;
#endif

varying vec4 v_fragmentColor;
varying vec2 v_texCoord;

uniform float intensity;

void main()
{
    vec4 texColor = texture2D(CC_Texture0, v_texCoord);
    vec3 base = texColor.rgb * v_fragmentColor.rgb;
    float alpha = texColor.a * v_fragmentColor.a;
    float flash = clamp(intensity, -1.0, 1.0);
    // Keep transparent texels transparent: modulate the flash by texel coverage.
    vec3 bright = mix(base, vec3(1.0), max(flash, 0.0) * texColor.a);
    vec3 dark = bright + vec3(min(flash, 0.0));
    gl_FragColor = vec4(clamp(dark, 0.0, 1.0), alpha);
}
