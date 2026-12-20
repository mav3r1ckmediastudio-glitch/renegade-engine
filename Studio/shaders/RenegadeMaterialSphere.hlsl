// Standalone Studio thumbnail. Sample the bound maps on an analytic sphere
// under fixed lights, independent of level lighting, weather and exposure.
#define GALLERY_ROOT "RootConstants(num32BitConstants=1,b999), CBV(b0), DescriptorTable(SRV(t0,numDescriptors=5)), DescriptorTable(Sampler(s0))"

cbuffer Preview : register(b0)
{
    float4 bounds;       // top left and extent in clip space
    float4 tint;
    float4 uvTransform;
    float4 emission;
    float4 surface;      // roughness, metalness, reflectance, normal strength
    float4 options;      // primary AO, spec/gloss, unlit, opacity enabled
    float4 specular;
};
Texture2D albedoMap : register(t0);
Texture2D normalMap : register(t1);
Texture2D surfaceMap : register(t2);
Texture2D emissionMap : register(t3);
Texture2D occlusionMap : register(t4);
SamplerState wrapped : register(s0);

struct Varying { float4 pos : SV_Position; float2 uv : TEXCOORD0; };

[RootSignature(GALLERY_ROOT)]
Varying SphereVS(uint id : SV_VertexID)
{
    Varying o;
    o.uv = float2(id & 1, id >> 1);
    o.pos = float4(bounds.xy + o.uv * bounds.zw, 0, 1);
    return o;
}

[RootSignature(GALLERY_ROOT)]
float4 SpherePS(Varying input) : SV_TARGET
{
    float2 p = (input.uv - float2(0.5,0.48)) * float2(2.18,-2.18);
    float r = length(p);
    float aa = max(fwidth(r), 0.001);
    float shadow = 0.68 * exp(-5 * p.x*p.x - 85 * (p.y+0.94)*(p.y+0.94));
    float3 N = normalize(float3(p, sqrt(saturate(1-dot(p,p)))));
    float3 T = normalize(float3(max(N.z,1e-4),0,-N.x));
    float3 B = cross(N,T);
    float2 uv = 0.5 + float2(atan2(N.x,max(N.z,1e-4)), -asin(clamp(N.y,-1,1))) / 3.14159265;
    uv = uv * uvTransform.xy + uvTransform.zw;
    float4 base = albedoMap.Sample(wrapped,uv) * tint;
    float4 packed = surfaceMap.Sample(wrapped,uv);
    float4 glow = emissionMap.Sample(wrapped,uv);
    float ao = lerp(1,packed.r,options.x) * occlusionMap.Sample(wrapped,uv).r;
    float2 xy = (normalMap.Sample(wrapped,uv).rg * 2 - 1) * surface.w;
    float3 n = normalize(T * xy.x + B * xy.y + N * sqrt(max(0.001,1-dot(xy,xy))));
    float rough = clamp(surface.x * packed.g,0.045,1);
    float metal = saturate(surface.y * packed.b);
    float refl = saturate(surface.z * packed.a);
    float3 f0 = specular.rgb * lerp(refl.xxx,base.rgb,metal);
    float3 diffuse = base.rgb * (1-max(refl,metal));
    if (options.y > 0)
    {
        rough = clamp(surface.x * (1-packed.a),0.045,1);
        f0 = specular.rgb * packed.rgb;
        diffuse = base.rgb * (1-saturate(max(f0.r,max(f0.g,f0.b))));
    }

    const float3 V = float3(0,0,1);
    const float3 key = normalize(float3(-0.55,0.78,0.6));
    const float3 fill = normalize(float3(0.8,0.25,0.5));
    float3 R = reflect(-V,n);
    float3 F = lerp(f0,max(f0,1-rough),pow(1-saturate(n.z),5));
    float3 light = 0.105 + 0.18*saturate(n.y*0.55+0.45);
    light += float3(1.08,1.03,0.96)*saturate(dot(n,key));
    light += float3(0.27,0.31,0.38)*saturate(dot(n,fill));
    // A soft studio horizon, an overhead softbox and a cool strip on the right.
    float horizon = smoothstep(-0.23-rough*0.4,0.12+rough*0.4,R.y);
    float3 env = lerp(float3(0.065,0.06,0.055),float3(0.53,0.61,0.72),horizon);
    float spread = rough*rough;
    float hot = pow(saturate(dot(R,key)),lerp(58,2.8,rough))*(1-spread)*4.3;
    float rim = pow(saturate(dot(R,normalize(float3(0.93,0.22,-0.55)))),lerp(65,4,rough));
    env += hot + float3(1.8,2.15,2.6)*rim*(1-0.78*rough);
    float3 rgb = options.z > 0 ? base.rgb : (diffuse * light + F * env) * ao;
    rgb += glow.rgb * glow.a * emission.rgb * emission.a;
    // The normal Studio UI render target expects display-referred colour.
    rgb = pow(saturate(rgb),1.0/2.2);
    float a = saturate((1-r)/aa+0.5) * lerp(1,base.a,options.w);
    float alpha = a + (1-a)*shadow;
    return float4(rgb*a/max(alpha,0.0001),alpha);
}
