typedef struct { Header io;
i64 g_queue[4194304];
i64 g_heights[4194305];
i64 g_bars[4194305];
i64 g_width;
i64 g_height;
i64 g_count;
i64 g_left;
i64 g_right;
i64 g_top;
i64 g_bottom;
i64 g_peak;
i64 g_inside;
i64 g_found;
} State;
typedef struct {
byte g_request[64];
byte g_result[1024];
byte g_cells[16777216];
byte g_seen[4194304];
byte g_fit[4194304];
} Buffers;
typedef struct { State state; Buffers buffers; } Arena;
_Static_assert(sizeof(Arena)<=536870912, "arena limit");
const unsigned slop_storage = sizeof(Arena);
static inline f64 p_argd(State *restrict s, Buffers *restrict b, i64 l_i)
{
i64 t1 = l_i;
i64 t2;
require(!__builtin_mul_overflow(t1,8LL,&t2));
require((u64)t2 <= 64-8);
u64 t3;
__builtin_memcpy(&t3,b->g_request+t2,8);
f64 t4 = from_bits64(t3);
return t4;
}
static inline i64 p_real(State *restrict s, Buffers *restrict b, i64 l_pos, f64 l_x)
{
i64 t5 = l_pos;
require((u64)t5 <= 1024-8);
f64 t6 = l_x;
u64 t7 = bits64(t6);
u64 t8 = t7;
__builtin_memcpy(b->g_result+t5,&t8,8);
return 0LL;
}
static inline i64 p_integer(State *restrict s, Buffers *restrict b, i64 l_pos, i64 l_x)
{
i64 t9 = l_x;
boolean t10 = t9 < 0LL;
if (t10)
{
i64 t11 = l_pos;
i64 t12 = l_x;
i64 t13;
require(!__builtin_add_overflow(4294967296LL,t12,&t13));
require((u64)t11 <= 1024 && (u64)4 <= 1024 - t11);
require((u64)t13 <= 4294967295ULL);
unsigned t14 = (unsigned)t13;
__builtin_memcpy(b->g_result+t11,&t14,4);
}
else
{
i64 t15 = l_pos;
i64 t16 = l_x;
require((u64)t15 <= 1024 && (u64)4 <= 1024 - t15);
require((u64)t16 <= 4294967295ULL);
unsigned t17 = (unsigned)t16;
__builtin_memcpy(b->g_result+t15,&t17,4);
}
return 0LL;
}
static inline i64 p_send(State *restrict s, Buffers *restrict b, i64 l_n)
{
i64 t18 = l_n;
require((u64)0LL <= 1024 && (u64)t18 <= 1024 - 0LL);
require(1LL == 1);
transfer(&s->io,b->g_result+0LL,t18,1);
return 0LL;
}
static inline i64 p_low(State *restrict s, Buffers *restrict b, i64 l_x, i64 l_y)
{
i64 t19 = l_x;
i64 t20 = l_y;
boolean t21 = t19 < t20;
if (t21)
{
i64 t22 = l_x;
return t22;
}
i64 t23 = l_y;
return t23;
}
static inline i64 p_high(State *restrict s, Buffers *restrict b, i64 l_x, i64 l_y)
{
i64 t24 = l_x;
i64 t25 = l_y;
boolean t26 = t24 > t25;
if (t26)
{
i64 t27 = l_x;
return t27;
}
i64 t28 = l_y;
return t28;
}
static inline i64 p_signed(State *restrict s, Buffers *restrict b, f64 l_x)
{
f64 t29 = l_x;
boolean t30 = __builtin_isnan(t29);
if (t30)
{
return 0LL;
}
f64 t31 = l_x;
f64 t32 = from_bits64(4746794007244308480ULL);
boolean t33 = t31 >= t32;
if (t33)
{
return 2147483647LL;
}
f64 t34 = l_x;
f64 t35 = from_bits64(4746794007248502784ULL);
f64 t36 = -t35;
boolean t37 = t34 <= t36;
if (t37)
{
i64 t38;
require(!__builtin_sub_overflow(0LL,2147483648LL,&t38));
return t38;
}
f64 t39 = l_x;
require(t39 >= -0x1p63 && t39 < 0x1p63);
i64 t40 = (i64)t39;
require((f64)t40 == t39);
return t40;
}
static inline f64 p_upper(State *restrict s, Buffers *restrict b, f64 l_x)
{
f64 t41 = l_x;
f64 t42 = from_bits64(4607182418800017408ULL);
boolean t43 = t41 > t42;
if (t43)
{
f64 t44 = from_bits64(4607182418800017408ULL);
return t44;
}
f64 t45 = l_x;
return t45;
}
static inline f64 p_unit(State *restrict s, Buffers *restrict b, f64 l_x)
{
f64 t46 = l_x;
f64 t47 = from_bits64(0ULL);
boolean t48 = t46 < t47;
if (t48)
{
f64 t49 = from_bits64(0ULL);
return t49;
}
f64 t50 = l_x;
f64 t51 = p_upper(s,b,t50);
return t51;
}
static inline f64 p_small(State *restrict s, Buffers *restrict b, f64 l_x, f64 l_y)
{
f64 t52 = l_x;
f64 t53 = l_y;
boolean t54 = t52 <= t53;
boolean t55 = t54;
if (!t55) {
f64 t56 = l_y;
boolean t57 = __builtin_isnan(t56);
t55=t57; }
if (t55)
{
f64 t58 = l_x;
return t58;
}
f64 t59 = l_y;
return t59;
}
static inline f64 p_big(State *restrict s, Buffers *restrict b, f64 l_x, f64 l_y)
{
f64 t60 = l_x;
f64 t61 = l_y;
boolean t62 = t60 >= t61;
boolean t63 = t62;
if (!t63) {
f64 t64 = l_y;
boolean t65 = __builtin_isnan(t64);
t63=t65; }
if (t63)
{
f64 t66 = l_x;
return t66;
}
f64 t67 = l_y;
return t67;
}
static inline i64 p_octet(State *restrict s, Buffers *restrict b, f64 l_x)
{
f64 t68 = l_x;
f64 t69 = p_unit(s,b,t68);
f64 t70 = from_bits64(4643176031446892544ULL);
f64 t71 = t69 * t70;
f64 t72 = __builtin_round(t71);
i64 t73 = p_signed(s,b,t72);
return t73;
}
static inline i64 p_rect(State *restrict s, Buffers *restrict b, i64 l_at, f64 l_x, f64 l_y, f64 l_w, f64 l_h)
{
i64 t74 = l_at;
f64 t75 = l_x;
i64 t76 = p_real(s,b,t74,t75);
require(t76 == 0);
i64 t77 = l_at;
i64 t78;
require(!__builtin_add_overflow(t77,8LL,&t78));
f64 t79 = l_y;
i64 t80 = p_real(s,b,t78,t79);
require(t80 == 0);
i64 t81 = l_at;
i64 t82;
require(!__builtin_add_overflow(t81,16LL,&t82));
f64 t83 = l_w;
i64 t84 = p_real(s,b,t82,t83);
require(t84 == 0);
i64 t85 = l_at;
i64 t86;
require(!__builtin_add_overflow(t85,24LL,&t86));
f64 t87 = l_h;
i64 t88 = p_real(s,b,t86,t87);
require(t88 == 0);
return 0LL;
}
static inline f64 p_tail(State *restrict s, Buffers *restrict b, f64 l_q)
{
f64 t89 = from_bits64(4575625393860169696ULL);
f64 t90 = -t89;
f64 t91 = l_q;
f64 t92 = t90 * t91;
f64 t93 = from_bits64(4599479398191104440ULL);
f64 t94 = t92 - t93;
f64 t95 = l_q;
f64 t96 = t94 * t95;
f64 t97 = from_bits64(4612588445841233752ULL);
f64 t98 = t96 - t97;
f64 t99 = l_q;
f64 t100 = t98 * t99;
f64 t101 = from_bits64(4612923906057058842ULL);
f64 t102 = t100 - t101;
f64 t103 = l_q;
f64 t104 = t102 * t103;
f64 t105 = from_bits64(4616611452376731079ULL);
f64 t106 = t104 + t105;
f64 t107 = l_q;
f64 t108 = t106 * t107;
f64 t109 = from_bits64(4613798575908835234ULL);
f64 t110 = t108 + t109;
f64 l_c=t110;
f64 t111 = from_bits64(4575625165243457492ULL);
f64 t112 = l_q;
f64 t113 = t111 * t112;
f64 t114 = from_bits64(4599480671287182180ULL);
f64 t115 = t113 + t114;
f64 t116 = l_q;
f64 t117 = t115 * t116;
f64 t118 = from_bits64(4612688371394471446ULL);
f64 t119 = t117 + t118;
f64 t120 = l_q;
f64 t121 = t119 * t120;
f64 t122 = from_bits64(4615636595525398809ULL);
f64 t123 = t121 + t122;
f64 t124 = l_q;
f64 t125 = t123 * t124;
f64 t126 = from_bits64(4607182418800017408ULL);
f64 t127 = t125 + t126;
f64 l_d=t127;
f64 t128 = l_c;
f64 t129 = l_d;
f64 t130 = t128 / t129;
return t130;
}
static inline f64 p_quantile(State *restrict s, Buffers *restrict b, f64 l_p)
{
f64 t131 = l_p;
f64 t132 = from_bits64(4607182418800017408ULL);
f64 t133 = from_bits64(4582646808030102946ULL);
f64 t134 = t132 - t133;
boolean t135 = t131 > t134;
if (t135)
{
f64 t136 = from_bits64(4611686018427387904ULL);
f64 t137 = -t136;
f64 t138 = from_bits64(4607182418800017408ULL);
f64 t139 = l_p;
f64 t140 = t138 - t139;
f64 t141 = __builtin_log(t140);
f64 t142 = t137 * t141;
f64 t143 = __builtin_sqrt(t142);
f64 t144 = p_tail(s,b,t143);
f64 t145 = -t144;
return t145;
}
f64 t146 = l_p;
f64 t147 = from_bits64(4602678819172646912ULL);
f64 t148 = t146 - t147;
f64 l_q=t148;
f64 t149 = l_q;
f64 t150 = l_q;
f64 t151 = t149 * t150;
f64 l_r=t151;
f64 t152 = from_bits64(4630783649499710757ULL);
f64 t153 = -t152;
f64 t154 = l_r;
f64 t155 = t153 * t154;
f64 t156 = from_bits64(4641977866302784411ULL);
f64 t157 = t155 + t156;
f64 t158 = l_r;
f64 t159 = t157 * t158;
f64 t160 = from_bits64(4643561801882352537ULL);
f64 t161 = t159 - t160;
f64 t162 = l_r;
f64 t163 = t161 * t162;
f64 t164 = from_bits64(4639072047187312667ULL);
f64 t165 = t163 + t164;
f64 t166 = l_r;
f64 t167 = t165 * t166;
f64 t168 = from_bits64(4629324591003634637ULL);
f64 t169 = t167 - t168;
f64 t170 = l_r;
f64 t171 = t169 * t170;
f64 t172 = from_bits64(4612826843888178297ULL);
f64 t173 = t171 + t172;
f64 l_a=t173;
f64 t174 = from_bits64(4632863646629758148ULL);
f64 t175 = -t174;
f64 t176 = l_r;
f64 t177 = t175 * t176;
f64 t178 = from_bits64(4639889312772538999ULL);
f64 t179 = t177 + t178;
f64 t180 = l_r;
f64 t181 = t179 * t180;
f64 t182 = from_bits64(4639682187405482194ULL);
f64 t183 = t181 - t182;
f64 t184 = l_r;
f64 t185 = t183 * t184;
f64 t186 = from_bits64(4634401141363829182ULL);
f64 t187 = t185 + t186;
f64 t188 = l_r;
f64 t189 = t187 * t188;
f64 t190 = from_bits64(4623665977116358694ULL);
f64 t191 = t189 - t190;
f64 t192 = l_r;
f64 t193 = t191 * t192;
f64 t194 = from_bits64(4607182418800017408ULL);
f64 t195 = t193 + t194;
f64 l_b=t195;
f64 t196 = l_a;
f64 t197 = l_q;
f64 t198 = t196 * t197;
f64 t199 = l_b;
f64 t200 = t198 / t199;
return t200;
}
static inline i64 p_add(State *restrict s, Buffers *restrict b, i64 l_at)
{
i64 t201 = l_at;
require((u64)t201 < 4194304);
i64 t202 = b->g_seen[t201];
boolean t203 = t202 == 0LL;
boolean t204 = t203;
if (t204) {
i64 t205 = l_at;
i64 t206;
require(!__builtin_mul_overflow(4LL,t205,&t206));
require((u64)t206 < 16777216);
i64 t207 = b->g_cells[t206];
boolean t208 = t207 >= 20LL;
t204=t208; }
if (t204)
{
i64 t209 = l_at;
require((u64)t209 < 4194304);
require((u64)1LL <= 255);
b->g_seen[t209]=1LL;
i64 t210 = s->g_count;
i64 t211 = l_at;
require((u64)t210 < 4194304);
s->g_queue[t210]=t211;
i64 t212 = s->g_count;
i64 t213;
require(!__builtin_add_overflow(t212,1LL,&t213));
s->g_count=t213;
}
return 0LL;
}
static inline i64 p_flood(State *restrict s, Buffers *restrict b, i64 l_start)
{
s->g_count=0LL;
s->g_peak=0LL;
s->g_inside=0LL;
i64 t214 = s->g_width;
s->g_left=t214;
i64 t215 = s->g_height;
s->g_top=t215;
s->g_right=0LL;
s->g_bottom=0LL;
i64 t216 = s->g_width;
i64 l_x0=t216;
i64 t217 = s->g_height;
i64 l_y0=t217;
i64 l_x1=0LL;
i64 l_y1=0LL;
i64 t218 = l_start;
i64 t219 = p_add(s,b,t218);
require(t219 == 0);
i64 l_i=0LL;
for (;;) {
i64 t220 = l_i;
i64 t221 = s->g_count;
boolean t222 = t220 < t221;
if (!t222) break;
{
i64 t223 = l_i;
require((u64)t223 < 4194304);
i64 t224 = s->g_queue[t223];
i64 l_at=t224;
i64 t225 = l_at;
i64 t226 = s->g_width;
require(t226 != 0);
require(t225 != (-9223372036854775807LL-1) || t226 != -1);
i64 t227 = t225 % t226;
i64 l_x=t227;
i64 t228 = l_at;
i64 t229 = s->g_width;
require(t229 != 0);
require(t228 != (-9223372036854775807LL-1) || t229 != -1);
i64 t230 = t228 / t229;
i64 l_y=t230;
i64 t231 = l_at;
i64 t232;
require(!__builtin_mul_overflow(t231,4LL,&t232));
require((u64)t232 < 16777216);
i64 t233 = b->g_cells[t232];
i64 l_value=t233;
i64 t234 = s->g_left;
i64 t235 = l_x;
i64 t236 = p_low(s,b,t234,t235);
s->g_left=t236;
i64 t237 = s->g_top;
i64 t238 = l_y;
i64 t239 = p_low(s,b,t237,t238);
s->g_top=t239;
i64 t240 = s->g_right;
i64 t241 = l_x;
i64 t242 = p_high(s,b,t240,t241);
s->g_right=t242;
i64 t243 = s->g_bottom;
i64 t244 = l_y;
i64 t245 = p_high(s,b,t243,t244);
s->g_bottom=t245;
i64 t246 = s->g_peak;
i64 t247 = l_value;
i64 t248 = p_high(s,b,t246,t247);
s->g_peak=t248;
i64 t249 = l_value;
boolean t250 = t249 >= 127LL;
if (t250)
{
i64 t251 = l_x0;
i64 t252 = l_x;
i64 t253 = p_low(s,b,t251,t252);
l_x0=t253;
i64 t254 = l_x1;
i64 t255 = l_x;
i64 t256 = p_high(s,b,t254,t255);
l_x1=t256;
i64 t257 = l_y0;
i64 t258 = l_y;
i64 t259 = p_low(s,b,t257,t258);
l_y0=t259;
i64 t260 = l_y1;
i64 t261 = l_y;
i64 t262 = p_high(s,b,t260,t261);
l_y1=t262;
i64 t263 = l_x1;
i64 t264 = l_x0;
i64 t265;
require(!__builtin_sub_overflow(t263,t264,&t265));
i64 t266 = l_y1;
i64 t267 = l_y0;
i64 t268;
require(!__builtin_sub_overflow(t266,t267,&t268));
i64 t269 = p_low(s,b,t265,t268);
i64 t270;
require(!__builtin_add_overflow(t269,1LL,&t270));
s->g_inside=t270;
}
i64 t271 = l_y;
i64 t272;
require(!__builtin_sub_overflow(t271,1LL,&t272));
i64 t273 = p_high(s,b,0LL,t272);
i64 l_row=t273;
for (;;) {
i64 t274 = l_row;
i64 t275 = l_y;
i64 t276;
require(!__builtin_add_overflow(t275,1LL,&t276));
boolean t277 = t274 <= t276;
boolean t278 = t277;
if (t278) {
i64 t279 = l_row;
i64 t280 = s->g_height;
boolean t281 = t279 < t280;
t278=t281; }
if (!t278) break;
{
i64 t282 = l_x;
i64 t283;
require(!__builtin_sub_overflow(t282,1LL,&t283));
i64 t284 = p_high(s,b,0LL,t283);
i64 l_col=t284;
for (;;) {
i64 t285 = l_col;
i64 t286 = l_x;
i64 t287;
require(!__builtin_add_overflow(t286,1LL,&t287));
boolean t288 = t285 <= t287;
boolean t289 = t288;
if (t289) {
i64 t290 = l_col;
i64 t291 = s->g_width;
boolean t292 = t290 < t291;
t289=t292; }
if (!t289) break;
{
i64 t293 = l_row;
i64 t294 = s->g_width;
i64 t295;
require(!__builtin_mul_overflow(t293,t294,&t295));
i64 t296 = l_col;
i64 t297;
require(!__builtin_add_overflow(t295,t296,&t297));
i64 t298 = p_add(s,b,t297);
require(t298 == 0);
i64 t299 = l_col;
i64 t300;
require(!__builtin_add_overflow(t299,1LL,&t300));
l_col=t300;
}
}
i64 t301 = l_row;
i64 t302;
require(!__builtin_add_overflow(t301,1LL,&t302));
l_row=t302;
}
}
i64 t303 = l_i;
i64 t304;
require(!__builtin_add_overflow(t303,1LL,&t304));
l_i=t304;
}
}
return 0LL;
}
static inline i64 p_interior(State *restrict s, Buffers *restrict b, f64 l_x, f64 l_y, f64 l_w, f64 l_h)
{
i64 t305 = s->g_right;
i64 t306 = s->g_left;
i64 t307;
require(!__builtin_sub_overflow(t305,t306,&t307));
i64 t308;
require(!__builtin_add_overflow(t307,1LL,&t308));
i64 l_columns=t308;
i64 l_i=0LL;
for (;;) {
i64 t309 = l_i;
i64 t310 = l_columns;
boolean t311 = t309 <= t310;
if (!t311) break;
{
i64 t312 = l_i;
require((u64)t312 < 4194305);
s->g_heights[t312]=0LL;
i64 t313 = l_i;
i64 t314;
require(!__builtin_add_overflow(t313,1LL,&t314));
l_i=t314;
}
}
i64 l_area=0LL;
i64 l_fx=0LL;
i64 l_fy=0LL;
i64 l_fw=0LL;
i64 l_fh=0LL;
i64 t315 = s->g_top;
i64 l_row=t315;
for (;;) {
i64 t316 = l_row;
i64 t317 = s->g_bottom;
boolean t318 = t316 <= t317;
if (!t318) break;
{
i64 l_used=0LL;
i64 l_col=0LL;
for (;;) {
i64 t319 = l_col;
i64 t320 = l_columns;
boolean t321 = t319 <= t320;
if (!t321) break;
{
i64 t322 = l_col;
i64 t323 = l_columns;
boolean t324 = t322 < t323;
if (t324)
{
i64 t325 = l_row;
i64 t326 = s->g_width;
i64 t327;
require(!__builtin_mul_overflow(t325,t326,&t327));
i64 t328 = s->g_left;
i64 t329;
require(!__builtin_add_overflow(t327,t328,&t329));
i64 t330 = l_col;
i64 t331;
require(!__builtin_add_overflow(t329,t330,&t331));
i64 l_at=t331;
i64 t332 = l_at;
require((u64)t332 < 4194304);
i64 t333 = b->g_seen[t332];
boolean t334 = t333 == 1LL;
boolean t335 = t334;
if (t335) {
i64 t336 = l_at;
i64 t337;
require(!__builtin_mul_overflow(t336,4LL,&t337));
i64 t338;
require(!__builtin_add_overflow(t337,1LL,&t338));
require((u64)t338 < 16777216);
i64 t339 = b->g_cells[t338];
boolean t340 = t339 == 255LL;
t335=t340; }
if (t335)
{
i64 t341 = l_col;
i64 t342 = l_col;
require((u64)t342 < 4194305);
i64 t343 = s->g_heights[t342];
i64 t344;
require(!__builtin_add_overflow(t343,1LL,&t344));
require((u64)t341 < 4194305);
s->g_heights[t341]=t344;
}
else
{
i64 t345 = l_col;
require((u64)t345 < 4194305);
s->g_heights[t345]=0LL;
}
}
for (;;) {
i64 t346 = l_used;
boolean t347 = t346 > 0LL;
boolean t348 = t347;
if (t348) {
i64 t349 = l_used;
i64 t350;
require(!__builtin_sub_overflow(t349,1LL,&t350));
require((u64)t350 < 4194305);
i64 t351 = s->g_bars[t350];
require((u64)t351 < 4194305);
i64 t352 = s->g_heights[t351];
i64 t353 = l_col;
require((u64)t353 < 4194305);
i64 t354 = s->g_heights[t353];
boolean t355 = t352 >= t354;
t348=t355; }
if (!t348) break;
{
i64 t356 = l_used;
i64 t357;
require(!__builtin_sub_overflow(t356,1LL,&t357));
l_used=t357;
i64 t358 = l_used;
require((u64)t358 < 4194305);
i64 t359 = s->g_bars[t358];
require((u64)t359 < 4194305);
i64 t360 = s->g_heights[t359];
i64 l_bar=t360;
i64 l_first=0LL;
i64 t361 = l_used;
boolean t362 = t361 > 0LL;
if (t362)
{
i64 t363 = l_used;
i64 t364;
require(!__builtin_sub_overflow(t363,1LL,&t364));
require((u64)t364 < 4194305);
i64 t365 = s->g_bars[t364];
i64 t366;
require(!__builtin_add_overflow(t365,1LL,&t366));
l_first=t366;
}
i64 t367 = l_bar;
i64 t368 = l_col;
i64 t369 = l_first;
i64 t370;
require(!__builtin_sub_overflow(t368,t369,&t370));
i64 t371;
require(!__builtin_mul_overflow(t367,t370,&t371));
i64 l_rectArea=t371;
i64 t372 = l_rectArea;
i64 t373 = l_area;
boolean t374 = t372 > t373;
if (t374)
{
i64 t375 = l_rectArea;
l_area=t375;
i64 t376 = s->g_left;
i64 t377 = l_first;
i64 t378;
require(!__builtin_add_overflow(t376,t377,&t378));
l_fx=t378;
i64 t379 = l_row;
i64 t380;
require(!__builtin_add_overflow(t379,1LL,&t380));
i64 t381 = l_bar;
i64 t382;
require(!__builtin_sub_overflow(t380,t381,&t382));
l_fy=t382;
i64 t383 = l_col;
i64 t384 = l_first;
i64 t385;
require(!__builtin_sub_overflow(t383,t384,&t385));
l_fw=t385;
i64 t386 = l_bar;
l_fh=t386;
}
}
}
i64 t387 = l_used;
i64 t388 = l_col;
require((u64)t387 < 4194305);
s->g_bars[t387]=t388;
i64 t389 = l_used;
i64 t390;
require(!__builtin_add_overflow(t389,1LL,&t390));
l_used=t390;
i64 t391 = l_col;
i64 t392;
require(!__builtin_add_overflow(t391,1LL,&t392));
l_col=t392;
}
}
i64 t393 = l_row;
i64 t394;
require(!__builtin_add_overflow(t393,1LL,&t394));
l_row=t394;
}
}
i64 t395 = l_fx;
i64 t396;
require(!__builtin_mul_overflow(t395,8LL,&t396));
f64 t397 = (f64)t396;
f64 t398 = p_argd(s,b,2LL);
f64 t399 = t397 - t398;
f64 l_a=t399;
i64 t400 = l_fy;
i64 t401;
require(!__builtin_mul_overflow(t400,8LL,&t401));
f64 t402 = (f64)t401;
f64 t403 = p_argd(s,b,2LL);
f64 t404 = t402 - t403;
f64 l_b=t404;
f64 t405 = l_a;
f64 t406 = l_x;
f64 t407 = p_big(s,b,t405,t406);
f64 l_cx=t407;
f64 t408 = l_b;
f64 t409 = l_y;
f64 t410 = p_big(s,b,t408,t409);
f64 l_cy=t410;
f64 t411 = l_a;
i64 t412 = l_fw;
i64 t413;
require(!__builtin_mul_overflow(t412,8LL,&t413));
f64 t414 = (f64)t413;
f64 t415 = t411 + t414;
f64 t416 = l_x;
f64 t417 = l_w;
f64 t418 = t416 + t417;
f64 t419 = p_small(s,b,t415,t418);
f64 t420 = l_cx;
f64 t421 = t419 - t420;
f64 l_cw=t421;
f64 t422 = l_b;
i64 t423 = l_fh;
i64 t424;
require(!__builtin_mul_overflow(t423,8LL,&t424));
f64 t425 = (f64)t424;
f64 t426 = t422 + t425;
f64 t427 = l_y;
f64 t428 = l_h;
f64 t429 = t427 + t428;
f64 t430 = p_small(s,b,t426,t429);
f64 t431 = l_cy;
f64 t432 = t430 - t431;
f64 l_ch=t432;
i64 t433 = l_area;
boolean t434 = t433 > 0LL;
boolean t435 = t434;
if (t435) {
f64 t436 = l_cw;
f64 t437 = from_bits64(0ULL);
boolean t438 = t436 > t437;
t435=t438; }
boolean t439 = t435;
if (t439) {
f64 t440 = l_ch;
f64 t441 = from_bits64(0ULL);
boolean t442 = t440 > t441;
t439=t442; }
if (t439)
{
f64 t443 = l_cx;
f64 t444 = l_cy;
f64 t445 = l_cw;
f64 t446 = l_ch;
i64 t447 = p_rect(s,b,40LL,t443,t444,t445,t446);
require(t447 == 0);
}
else
{
f64 t448 = from_bits64(0ULL);
f64 t449 = from_bits64(0ULL);
f64 t450 = from_bits64(0ULL);
f64 t451 = from_bits64(0ULL);
i64 t452 = p_rect(s,b,40LL,t448,t449,t450,t451);
require(t452 == 0);
}
return 0LL;
}
static inline i64 p_patch(State *restrict s, Buffers *restrict b)
{
i64 t453 = s->g_inside;
boolean t454 = t453 == 0LL;
if (t454)
{
return 255LL;
}
i64 t455 = s->g_left;
i64 t456;
require(!__builtin_mul_overflow(t455,8LL,&t456));
f64 t457 = (f64)t456;
f64 t458 = p_argd(s,b,2LL);
f64 t459 = t457 - t458;
f64 l_a=t459;
i64 t460 = s->g_top;
i64 t461;
require(!__builtin_mul_overflow(t460,8LL,&t461));
f64 t462 = (f64)t461;
f64 t463 = p_argd(s,b,2LL);
f64 t464 = t462 - t463;
f64 l_b=t464;
f64 t465 = l_a;
f64 t466 = from_bits64(0ULL);
f64 t467 = p_big(s,b,t465,t466);
f64 l_x=t467;
f64 t468 = l_b;
f64 t469 = from_bits64(0ULL);
f64 t470 = p_big(s,b,t468,t469);
f64 l_y=t470;
f64 t471 = l_a;
i64 t472 = s->g_right;
i64 t473 = s->g_left;
i64 t474;
require(!__builtin_sub_overflow(t472,t473,&t474));
i64 t475;
require(!__builtin_add_overflow(t474,1LL,&t475));
i64 t476;
require(!__builtin_mul_overflow(t475,8LL,&t476));
f64 t477 = (f64)t476;
f64 t478 = t471 + t477;
f64 t479 = p_argd(s,b,6LL);
f64 t480 = p_small(s,b,t478,t479);
f64 t481 = l_x;
f64 t482 = t480 - t481;
f64 l_w=t482;
f64 t483 = l_b;
i64 t484 = s->g_bottom;
i64 t485 = s->g_top;
i64 t486;
require(!__builtin_sub_overflow(t484,t485,&t486));
i64 t487;
require(!__builtin_add_overflow(t486,1LL,&t487));
i64 t488;
require(!__builtin_mul_overflow(t487,8LL,&t488));
f64 t489 = (f64)t488;
f64 t490 = t483 + t489;
f64 t491 = p_argd(s,b,7LL);
f64 t492 = p_small(s,b,t490,t491);
f64 t493 = l_y;
f64 t494 = t492 - t493;
f64 l_h=t494;
f64 t495 = l_w;
f64 t496 = from_bits64(0ULL);
boolean t497 = t495 <= t496;
boolean t498 = t497;
if (!t498) {
f64 t499 = l_h;
f64 t500 = from_bits64(0ULL);
boolean t501 = t499 <= t500;
t498=t501; }
if (t498)
{
return 255LL;
}
f64 t502 = from_bits64(4607182418800017408ULL);
i64 t503 = s->g_inside;
i64 t504;
require(!__builtin_mul_overflow(t503,8LL,&t504));
f64 t505 = (f64)t504;
f64 t506 = from_bits64(4620693217682128896ULL);
f64 t507 = t505 - t506;
f64 t508 = from_bits64(4611686018427387904ULL);
f64 t509 = p_argd(s,b,3LL);
f64 t510 = t508 * t509;
f64 t511 = t507 - t510;
f64 t512 = p_big(s,b,t502,t511);
f64 l_side=t512;
i64 t513 = s->g_peak;
f64 t514 = (f64)t513;
f64 t515 = from_bits64(4643176031446892544ULL);
f64 t516 = t514 / t515;
f64 l_coverage=t516;
f64 t517 = l_coverage;
f64 t518 = from_bits64(4607002274814922588ULL);
boolean t519 = t517 < t518;
if (t519)
{
f64 t520 = from_bits64(4607182418800017408ULL);
f64 t521 = l_side;
f64 t522 = from_bits64(4611686018427387904ULL);
f64 t523 = p_argd(s,b,4LL);
f64 t524 = t522 * t523;
f64 t525 = from_bits64(4607182418800017408ULL);
f64 t526 = l_coverage;
f64 t527 = t525 + t526;
f64 t528 = from_bits64(4602678819172646912ULL);
f64 t529 = t527 * t528;
f64 t530 = p_quantile(s,b,t529);
f64 t531 = t524 * t530;
f64 t532 = p_small(s,b,t521,t531);
f64 t533 = p_big(s,b,t520,t532);
l_side=t533;
}
i64 t534 = s->g_found;
boolean t535 = t534 < 128LL;
if (t535)
{
f64 t536 = l_x;
f64 t537 = l_y;
f64 t538 = l_w;
f64 t539 = l_h;
i64 t540 = p_rect(s,b,0LL,t536,t537,t538,t539);
require(t540 == 0);
f64 t541 = l_side;
i64 t542 = p_real(s,b,32LL,t541);
require(t542 == 0);
f64 t543 = l_x;
f64 t544 = l_y;
f64 t545 = l_w;
f64 t546 = l_h;
i64 t547 = p_interior(s,b,t543,t544,t545,t546);
require(t547 == 0);
i64 t548 = p_send(s,b,72LL);
require(t548 == 0);
}
i64 t549 = s->g_found;
i64 t550;
require(!__builtin_add_overflow(t549,1LL,&t550));
s->g_found=t550;
f64 t551 = p_argd(s,b,5LL);
f64 t552 = from_bits64(0ULL);
boolean t553 = t551 > t552;
if (t553)
{
f64 t554 = l_side;
f64 t555 = from_bits64(4616189618054758400ULL);
f64 t556 = p_argd(s,b,5LL);
f64 t557 = t555 * t556;
f64 t558 = t554 / t557;
i64 t559 = p_octet(s,b,t558);
return t559;
}
return 255LL;
}
static inline i64 p_main(State *restrict s, Buffers *restrict b)
{
require((u64)0LL <= 64 && (u64)64LL <= 64 - 0LL);
require(0LL == 0);
i64 t560 = transfer(&s->io,b->g_request+0LL,64LL,0);
boolean t561 = t560 != 64LL;
if (t561)
{
return 1LL;
}
f64 t562 = p_argd(s,b,0LL);
require(t562 >= -0x1p63 && t562 < 0x1p63);
i64 t563 = (i64)t562;
require((f64)t563 == t562);
s->g_width=t563;
f64 t564 = p_argd(s,b,1LL);
require(t564 >= -0x1p63 && t564 < 0x1p63);
i64 t565 = (i64)t564;
require((f64)t565 == t564);
s->g_height=t565;
i64 t566 = s->g_width;
boolean t567 = t566 < 1LL;
boolean t568 = t567;
if (!t568) {
i64 t569 = s->g_height;
boolean t570 = t569 < 1LL;
t568=t570; }
boolean t571 = t568;
if (!t571) {
i64 t572 = s->g_width;
i64 t573 = s->g_height;
i64 t574;
require(!__builtin_mul_overflow(t572,t573,&t574));
boolean t575 = t574 > 4194304LL;
t571=t575; }
if (t571)
{
return 1LL;
}
i64 t576 = s->g_width;
i64 t577 = s->g_height;
i64 t578;
require(!__builtin_mul_overflow(t576,t577,&t578));
i64 l_size=t578;
i64 t579 = l_size;
i64 t580;
require(!__builtin_mul_overflow(t579,4LL,&t580));
require((u64)0LL <= 16777216 && (u64)t580 <= 16777216 - 0LL);
require(0LL == 0);
i64 t581 = transfer(&s->io,b->g_cells+0LL,t580,0);
i64 t582 = l_size;
i64 t583;
require(!__builtin_mul_overflow(t582,4LL,&t583));
boolean t584 = t581 != t583;
if (t584)
{
return 1LL;
}
i64 l_i=0LL;
for (;;) {
i64 t585 = l_i;
i64 t586 = l_size;
boolean t587 = t585 < t586;
if (!t587) break;
{
i64 t588 = l_i;
require((u64)t588 < 4194304);
i64 t589 = b->g_seen[t588];
boolean t590 = t589 == 0LL;
if (t590)
{
i64 t591 = l_i;
i64 t592;
require(!__builtin_mul_overflow(t591,4LL,&t592));
require((u64)t592 < 16777216);
i64 t593 = b->g_cells[t592];
boolean t594 = t593 >= 20LL;
if (t594)
{
i64 t595 = l_i;
i64 t596 = p_flood(s,b,t595);
require(t596 == 0);
i64 t597 = p_patch(s,b);
i64 l_v=t597;
i64 l_j=0LL;
for (;;) {
i64 t598 = l_j;
i64 t599 = s->g_count;
boolean t600 = t598 < t599;
if (!t600) break;
{
i64 t601 = l_j;
require((u64)t601 < 4194304);
i64 t602 = s->g_queue[t601];
require((u64)t602 < 4194304);
require((u64)2LL <= 255);
b->g_seen[t602]=2LL;
i64 t603 = l_j;
require((u64)t603 < 4194304);
i64 t604 = s->g_queue[t603];
i64 t605 = l_v;
require((u64)t604 < 4194304);
require((u64)t605 <= 255);
b->g_fit[t604]=t605;
i64 t606 = l_j;
i64 t607;
require(!__builtin_add_overflow(t606,1LL,&t607));
l_j=t607;
}
}
}
else
{
i64 t608 = l_i;
require((u64)t608 < 4194304);
require((u64)255LL <= 255);
b->g_fit[t608]=255LL;
}
}
i64 t609 = l_i;
i64 t610;
require(!__builtin_add_overflow(t609,1LL,&t610));
l_i=t610;
}
}
i64 t611 = s->g_found;
i64 l_padded=t611;
for (;;) {
i64 t612 = l_padded;
boolean t613 = t612 < 128LL;
if (!t613) break;
{
i64 t614 = p_send(s,b,72LL);
require(t614 == 0);
i64 t615 = l_padded;
i64 t616;
require(!__builtin_add_overflow(t615,1LL,&t616));
l_padded=t616;
}
}
i64 t617 = s->g_found;
i64 t618 = p_integer(s,b,0LL,t617);
require(t618 == 0);
i64 t619 = p_send(s,b,4LL);
require(t619 == 0);
i64 t620 = l_size;
require((u64)0LL <= 4194304 && (u64)t620 <= 4194304 - 0LL);
require(1LL == 1);
transfer(&s->io,b->g_fit+0LL,t620,1);
return 0LL;
}
int slop_run(void *arena, void *fault) {
Arena *a=arena; a->state.io.fault=fault;
i64 status=p_main(&a->state,&a->buffers); return (u64)status<=255 ? (int)status : 2; }
