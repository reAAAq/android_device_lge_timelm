// SPDX-License-Identifier: Apache-2.0
precision highp float;
uniform vec2 viewport;
uniform float time;
float ridge(float x) {
    return 0.055*sin(6.1*x+0.6) + 0.027*sin(17.0*x) + 0.009*cos(44.0*x);
}
float hash(vec2 p) {
    return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);
}
void main() {
    vec2 uv=gl_FragCoord.xy/viewport;
    vec2 p=(uv-vec2(0.5,0.425))*vec2(viewport.x/viewport.y,1.0);
    float radius=min(0.156,0.245*viewport.x/viewport.y);
    vec2 sun=p-vec2(0.0,0.128+0.009*sin(time*0.55));
    float d=length(sun);
    vec3 col=mix(vec3(0.96,0.35,0.28),vec3(0.055,0.075,0.21),smoothstep(0.0,0.415,p.y));
    col=mix(col,vec3(0.014,0.026,0.083),smoothstep(0.31,0.65,p.y));
    vec2 cell=floor(gl_FragCoord.xy/22.0);
    vec2 star=fract(gl_FragCoord.xy/22.0)-0.5;
    float seed=hash(cell);
    col+=vec3(0.8,0.93,1.0)*step(0.86,seed)*smoothstep(0.15,0.42,p.y)*
         (1.0-smoothstep(0.01,0.075,length(star)))*(0.61+0.35*sin(time*1.6+seed*60.));
    col+=vec3(0.39,0.12,0.05)*exp(-abs(d-radius)*11.0);
    float band=fract((sun.y+0.04*time)*61.0);
    float mask=smoothstep(-0.005,0.006,band-clamp(0.07-sun.y*2.,0.,0.46));
    col=mix(col,mix(vec3(1.,0.28,0.26),vec3(1.,0.98,0.63),smoothstep(-radius,radius,sun.y)),
            mask*(1.-smoothstep(radius-0.001,radius,d)));
    for(int i=0;i<4;i++) {
        float z=float(i);
        float h=0.07-0.034*z+0.16*abs(p.x)+ridge(p.x*1.5+z*5.0+time*(0.011+z*0.006));
        col=mix(col,mix(vec3(0.36,0.16,0.38),vec3(0.025,0.04,0.135),z/3.),1.-smoothstep(h,h+0.002,p.y));
    }
    if (p.y<0.0) {
        float depth=-p.y;
        float t=1./(depth+0.04);
        float line=fract(t*1.45+time*0.74);
        float x=abs(fract(p.x*t*0.75+0.5)-0.5);
        float grid=1.-smoothstep(0.005,0.03,min(x,min(line,1.-line)));
        float wave=sin(135.*depth+time*2.1+sin(p.x*36.0));
        float shine=exp(-abs(p.x+0.014*wave)*15.0)*exp(-depth*9.0);
        col=vec3(0.012,0.028,0.095)+vec3(0.015,0.58,0.61)*grid*
            smoothstep(0.,0.06,depth)*(1.-smoothstep(0.19,0.42,depth));
        col+=vec3(1.,0.37,0.14)*shine*(0.62+0.35*wave);
    }
    col+=vec3(0.5,0.75,0.65)*exp(-abs(p.y)*500.0);
    gl_FragColor=vec4(col,1.);
}
