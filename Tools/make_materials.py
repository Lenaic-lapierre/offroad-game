# Fabrique les materiaux du jeu. Lancer Tools/make-materials.sh, pas ce fichier directement.
import os
import sys
import unreal

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
from materials_common import *


# Commun aux trois sorties du sol. WP en cm, Tread = (distance roulee en m, position en travers), State = (nettete, creux en m).
GROUND = NOISE + """
float Creux = State.y;
float Humide = VA;
float Garde = 0.42 + 0.20 * smoothstep(0.30, 0.65, VA);
Humide = saturate(Humide + Eau * Garde * (1 - VA));
float Tache = B.Fbm(WP.xy / 140.0);
float Grain = B.Fbm(WP.xy / 6.0);
float Vu = max(length(fwidth(WP.xy)), 0.001);          // cm par pixel
float Pres = saturate(1.4 - Vu / 2.5);
// Crampons en chevrons, tous les 12 cm.
float Bord = abs(Tread.y);
float Pas = frac(Tread.x / 0.12 + Bord * 0.55);
float Crampon = smoothstep(0.06, 0.16, Pas) * (1 - smoothstep(0.52, 0.64, Pas));
Crampon *= smoothstep(0.05, 0.13, Bord) * (1 - smoothstep(0.88, 1.0, Bord)) * State.x * Pres;
// L'eau reste au fond des creux quand la terre est gorgee.
float Flaque = smoothstep(0.62, 0.90, Humide) * smoothstep(0.03, 0.09, Creux + (Tache - 0.5) * 0.09);
"""

GROUND_COLOR = GROUND + """
float3 C = VC * VC;
float Herbe = saturate((C.g - C.r) * 45.0);
float3 Terre = lerp(float3(0.128, 0.094, 0.062), float3(0.090, 0.062, 0.040), Tache);
float Remue = saturate(abs(Creux) / 0.022);
C = lerp(C, Terre, Herbe * saturate(Remue * 1.2 + smoothstep(0.55, 0.85, Humide) * 0.75));
C *= 0.78 + 0.44 * Tache;
C *= 0.86 + 0.28 * Grain * Pres + 0.14 * (1 - Pres);
C *= lerp(1.0, 0.40, smoothstep(0.22, 0.85, Humide));
C *= 1 - 0.30 * Crampon;
C = lerp(C, C * 0.45 + float3(0.006, 0.005, 0.003), Flaque);
return C;
"""

GROUND_ROUGH = GROUND + """
float R = lerp(0.96, 0.42, smoothstep(0.35, 0.95, Humide)) - 0.10 * (Grain - 0.5) * Pres;
return lerp(R, 0.07, Flaque);
"""

GROUND_NORMAL = GROUND + """
float H = (Grain - 0.5) * 1.3 * Pres + (B.Fbm(WP.xy / 1.6) - 0.5) * 0.35 * saturate(1.2 - Vu) - Crampon * 1.6;
H *= 1 - Flaque;
H += Flaque * Pluie * 0.10 * sin(B.Value(WP.xy / 3.0 + Temps * 9.0) * 12.0) * Pres;
float3 N = normalize(VN);
float3 DX = ddx(WP), DY = ddy(WP);
float3 R1 = cross(DY, N), R2 = cross(N, DX);
float Det = dot(DX, R1);
float3 G = sign(Det) * (ddx(H) * R1 + ddy(H) * R2);
return normalize(max(abs(Det), 1e-5) * N - G);
"""

# L'eau courante. Q : (le long du courant, en travers), en metres. Le bruit se repete tous les 64 m le long du courant : les troncons
# se raccordent sans couture. Deux instants de la meme eau se relaient : sinon le courant, plus rapide au milieu, etirerait l'ecume sans fin.
EAU = NOISE + """
struct FCourant
{
	float Hasard(float2 P) { P = frac(P * float2(0.1031, 0.1130)); P += dot(P, P.yx + 33.33); return frac((P.x + P.y) * P.x * 7.13); }
	float Grain(float2 P, float Tour)
	{
		float2 I = floor(P), F = frac(P); F = F * F * (3 - 2 * F);
		float A = I.x - Tour * floor(I.x / Tour), C = A + 1 >= Tour ? 0 : A + 1;
		return lerp(lerp(Hasard(float2(A, I.y)), Hasard(float2(C, I.y)), F.x), lerp(Hasard(float2(A, I.y + 1)), Hasard(float2(C, I.y + 1)), F.x), F.y);
	}
	// F : grains par metre, le long et en travers. Le premier est entier ou une moitie.
	float Couche(float2 Q, float2 F, float Fin)
	{
		return 0.60 * Grain(Q * F, 64.0 * F.x) + 0.28 * Grain(Q * F * 2.0 + float2(0, 17.1), 128.0 * F.x) + 0.12 * lerp(0.5, Grain(Q * F * 4.0 + float2(0, 5.7), 256.0 * F.x), Fin);
	}
	float Coule(float2 Q, float V, float2 F, float T, float Fin)
	{
		const float Duree = 1.7;
		float2 Ph = float2(frac(T / Duree), frac(T / Duree + 0.5)), N = floor(float2(T / Duree, T / Duree + 0.5));
		N = N - 32.0 * floor(N / 32.0);
		float A = Couche(Q - float2(V * (Ph.x - 0.5) * Duree, 7.3 * N.x), F, Fin), C = Couche(Q - float2(V * (Ph.y - 0.5) * Duree, 7.3 * N.y + 3.7), F, Fin);
		float Part = abs(2.0 * Ph.x - 1.0);
		return 0.5 + (lerp(A, C, Part) - 0.5) / sqrt(Part * Part + (1.0 - Part) * (1.0 - Part));
	}
	// Des cellules : 0 sur leurs bords, plus au milieu.
	float Cellule(float2 P, float Tour)
	{
		float2 I = floor(P), F = frac(P);
		float A = 8.0, C = 8.0;
		for (int Y = -1; Y <= 1; ++Y)
		{
			for (int X = -1; X <= 1; ++X)
			{
				float GX = I.x + X, GY = I.y + Y;
				GX -= Tour * floor(GX / Tour);
				float2 O = float2(X + Hasard(float2(GX, GY)), Y + Hasard(float2(GX + 0.37, GY + 11.3))) - F;
				float D = dot(O, O);
				if (D < A) { C = A; A = D; } else { C = min(C, D); }
			}
		}
		return sqrt(C) - sqrt(A);
	}
	// La dentelle de l'ecume : un filet blanc, troue d'eau claire, qui descend avec le courant.
	float Dentelle(float2 Q, float V, float T)
	{
		const float Duree = 1.7;
		float2 Ph = float2(frac(T / Duree), frac(T / Duree + 0.5)), N = floor(float2(T / Duree, T / Duree + 0.5));
		N = N - 32.0 * floor(N / 32.0);
		const float2 F = float2(2.0, 3.1);
		float A = Cellule((Q - float2(V * (Ph.x - 0.5) * Duree, 7.3 * N.x)) * F, 128.0), C = Cellule((Q - float2(V * (Ph.y - 0.5) * Duree, 7.3 * N.y + 3.7)) * F, 128.0);
		return lerp(1.0 - smoothstep(0.03, 0.34, A), 1.0 - smoothstep(0.03, 0.34, C), abs(2.0 * Ph.x - 1.0));
	}
};
FCourant E;
float2 Q = UV.yx;
float V = VC.g * 4.0 * (1 + 0.8 * Eau), Fond = VC.r * 2.0 + 0.38 * Eau, Blanc = saturate(VC.b + 0.25 * Eau * step(0.05, VC.b));
"""

# Les bosses de l'eau, de 0 a 1 : de gros bouillons, des filets etires par le courant, et des bulles.
BOUILLON = """
float Vu = max(length(fwidth(WP)) / 100.0, 0.0005);
float Pres = saturate(1.5 - Vu / 0.10), Moyen = saturate(1.5 - Vu / 0.28);
float Gros = E.Coule(Q, V, float2(0.5, 0.95), Temps, 1.0);
float Filet = lerp(0.5, E.Coule(Q + 0.35 * (Gros - 0.5), V * 1.15, float2(1.0, 4.2), Temps + 0.6, Moyen), Moyen);
float Bulle = lerp(0.5, E.Coule(Q, V * 0.9, float2(5.0, 6.5), Temps + 1.1, Pres), Pres);
float Bosse = saturate((0.44 * Gros + 0.38 * Filet + 0.18 * Bulle - 0.5) * 2.7 + 0.5);
"""

WATER_NORMAL = EAU + BOUILLON + """
float2 P = WP.xy / 100.0;
float3 Net = saturate(1.35 - Vu / float3(0.42, 0.095, 0.035));
float H = dot(Net * (float3(Gros, Filet, Bulle) - 0.5), lerp(float3(0.10, 0.040, 0.007), float3(0.52, 0.22, 0.050), Blanc)) * 100.0;
float2 D = P - Jeep.xy / 100.0;
D -= 512.0 * round(D / 512.0);
float L = length(D);
H += Jeep.w * min(Jeep.z, 4.0) * 1.1 * sin(L * 7.0 - Temps * 11.0) * exp(-L * 0.55) * step(0.6, L);
float2 Case = floor(P * 3.0);
float Age = frac(Temps * 1.3 + B.Hash(Case));
float Rond = length(frac(P * 3.0) - 0.5 - 0.25 * (float2(B.Hash(Case + 3.1), B.Hash(Case + 7.7)) - 0.5));
H += (1 - Blanc) * Pluie * 0.55 * sin((Rond - Age * 0.5) * 45.0) * exp(-abs(Rond - Age * 0.5) * 22.0) * (1 - Age);
float3 N = normalize(VN);
float3 DX = ddx(WP), DY = ddy(WP);
float3 R1 = cross(DY, N), R2 = cross(N, DX);
float Det = dot(DX, R1);
float3 G = sign(Det) * (ddx(H) * R1 + ddy(H) * R2);
return normalize(max(abs(Det), 1e-5) * N - G);
"""

# La part d'ecume : partout dans les chutes, en dentelle dans les pentes douces, un filet sur les bords.
WATER_FOAM = EAU + BOUILLON + """
float2 P = WP.xy / 100.0;
float Rive = 1 - smoothstep(0.02, 0.16, Fond);
float2 D = P - Jeep.xy / 100.0;
D -= 512.0 * round(D / 512.0);
float Sillage = Jeep.w * saturate(Jeep.z / 4.0) * (1 - smoothstep(1.0, 3.0, length(D))) * 0.6;
float Force = 1.12 * pow(Blanc, 0.8) + 0.12 * Rive * step(0.02, VC.g) + 0.80 * Sillage;
// Sur les quelques centimetres du bord, l'eau redevient claire : pas de trait net contre la terre.
float Trous = lerp(0.42, E.Dentelle(Q + 0.30 * float2(Gros - 0.5, Filet - 0.5), V, Temps + 0.3), saturate(1.5 - Vu / 0.11)) - 0.42;
float Nappe = Bosse + Force - 1.0 + 0.55 * Trous * saturate(1.45 - Force) + 0.35 * (Bulle - 0.5);
return smoothstep(0.02, 0.36, Nappe) * smoothstep(0.0, 0.10, Fond + 0.05 * (Bosse - 0.5));
"""

WATER_COLOR = EAU + BOUILLON + """
// Le haut des bouillons est blanc, les creux laissent voir l'eau bleu-vert.
float Clair = smoothstep(0.10, 0.90, 0.72 * Bosse + 0.55 * (Bulle - 0.5) + 0.35 * (Filet - 0.5) + 0.14 + 0.10 * (Blanc - 0.7));
return Ecume * lerp(float3(0.215, 0.262, 0.280), float3(0.72, 0.745, 0.755), Clair);
"""


# Le lointain : photos aeriennes et pentes de la carte, plus un grain qui casse les pixels de 4 m. WP en cm.
# @MinX et les autres : les bornes de la carte, lues dans World.h (materials_common.py). Le pourtour : 32 m par pixel.
FAR_PLACE = """
float2 P = WP.xy / 100.0;
float2 Precis = (float2(P.y - @MinY, P.x - @MinX) / @StepM + 0.5) / float2(@SideY, @SideX);
float2 Large = (float2(P.y - @OuterMinY, P.x - @OuterMinX) / @OuterStepM + 0.5) / float2(@OuterY, @OuterX);
"""
FAR = NOISE + FAR_PLACE + """
float2 Bord = min(P - float2(@MinX, @MinY), float2(@MaxX, @MaxY) - P);
float Dedans = saturate(min(Bord.x, Bord.y) / 90.0);
float2 Plat = lerp(LN.xy, PN.xy, Dedans) * 2.0 - 1.0039;
float3 Sol = normalize(float3(Plat, sqrt(saturate(1.0 - dot(Plat, Plat)))));
float Vu = max(length(fwidth(P)), 0.01);                 // metres par pixel
float Pente = 1 - Sol.z;
float Petit = lerp(B.Fbm(P / 7.0), 0.5, saturate(Vu / 6.0));
float Fin = lerp(B.Fbm(P / 1.3), 0.5, saturate(Vu / 1.1));
float Moyen = lerp(B.Fbm(P / 38.0 + 11.3), 0.5, saturate(Vu / 30.0));
float Strate = lerp(B.Fbm(float2((P.x + P.y) / 26.0, WP.z / 420.0 + (Moyen - 0.5) * 3.0)), 0.5, saturate(Vu / 9.0));
float Roche = smoothstep(0.16, 0.34, Pente + (Petit - 0.5) * 0.12);
"""

FAR_COLOR = FAR + """
float3 C = lerp(LC, PC, Dedans);
float Blanc = smoothstep(0.30, 0.55, min(C.r, C.b));
C *= lerp(0.70 + 0.34 * Petit + 0.26 * Fin, 1.0, Blanc);
C *= lerp(1.0, 0.62 + 0.76 * Strate, Roche * (1 - Blanc));
C *= lerp(1.0, 0.60, Eau * (1 - Blanc));
return saturate(C);
"""

FAR_NORMAL = FAR + """
float H = (Petit - 0.5) * 170.0 + (Fin - 0.5) * 26.0 + (Moyen - 0.5) * 500.0 * Roche + (Strate - 0.5) * 260.0 * Roche;
float3 N = Sol;
float3 DX = ddx(WP), DY = ddy(WP);
float3 R1 = cross(DY, N), R2 = cross(N, DX);
float Det = dot(DX, R1);
float3 G = sign(Det) * (ddx(H) * R1 + ddy(H) * R2);
return normalize(lerp(N, normalize(max(abs(Det), 1e-5) * N - G), 0.6));
"""

# Le vent court sur le lac : de longues rides en travers, par plaques, et entre elles un miroir. Quatre tailles de rides dont aucune
# n'est multiple d'une autre, et des plaques larges de plus de 100 m : le motif ne se repete jamais.
VENT = NOISE + """
struct FVent
{
	FBruit B;
	float2 Pente(float2 P, float Angle, float2 Taille, float Court, float Fort, float Vu)
	{
		float S = sin(Angle), C = cos(Angle);
		float2 Q = float2(C * P.x + S * P.y - Court, C * P.y - S * P.x) / Taille;
		const float E = 0.18;
		float A = B.Value(Q), X = B.Value(Q + float2(E, 0)) - A, Y = B.Value(Q + float2(0, E)) - A;
		float2 D = float2(X / Taille.x, Y / Taille.y) / E * Taille.x * Fort * saturate(1.4 - 2.6 * Vu / Taille.x);
		return float2(C * D.x - S * D.y, S * D.x + C * D.y);
	}
};
FVent W;
W.B = B;
float Vu = max(length(fwidth(WP.xy)), 0.01) / 100.0;
float2 P = WP.xy / 100.0;
P += 5.0 * float2(B.Value(P / 31.0) - 0.5, B.Value(P / 37.0 + 9.0) - 0.5);
float Plaque = smoothstep(0.36, 0.62, 0.65 * B.Fbm(P / 175.0 + float2(Temps * 0.006, 3.0)) + 0.35 * B.Fbm(P / 43.0 - float2(Temps * 0.015, 0.0)));
Plaque = lerp(saturate(0.14 + 0.86 * Plaque), 1.0, 0.8 * Pluie);
"""

LAKE_NORMAL = VENT + """
float2 Pente = W.Pente(P, 0.62, float2(0.55, 1.7), Temps * 0.45, 0.10, Vu) + W.Pente(P, 0.35, float2(1.45, 5.3), Temps * 0.75, 0.13, Vu)
	+ W.Pente(P, 0.78, float2(4.1, 15.0), Temps * 1.15, 0.085, Vu) + W.Pente(P, 0.50, float2(13.0, 41.0), Temps * 1.7, 0.035, Vu);
Pente *= Plaque * (1 + 1.2 * Pluie);
return normalize(float3(-Pente, 1));
"""


# Le barrage. UV en metres : le long du mur, puis le long du profil. Un joint tous les 16 m, une levee de beton tous les 3,2 m.
CONCRETE = NOISE + """
float Vu = max(length(fwidth(UV)), 0.001);
float2 Plot = UV / float2(16.0, 3.2);
float2 D = abs(frac(Plot - 0.5) - 0.5) * float2(16.0, 3.2);
float2 Large = float2(0.07, 0.035);
float2 Trait = saturate((Large + 0.7 * Vu - D) / (1.4 * Vu)) * saturate(2.0 * Large / Vu);
float Bloc = B.Hash(floor(Plot) + 3.0), Tache = B.Fbm(UV / float2(37.0, 61.0)), Moyen = B.Fbm(UV / 5.0 + 7.0);
float Coulure = B.Fbm(float2(UV.x * 0.55, UV.y * 0.03 + 3.0));
float Grain = lerp(B.Fbm(UV * 9.0), 0.5, saturate(Vu * 7.0));
float3 C = float3(0.50, 0.485, 0.45) * (0.86 + 0.10 * Bloc) * (0.74 + 0.52 * Tache) * (0.90 + 0.20 * Moyen) * (0.84 + 0.32 * Grain);
C *= lerp(1.0, 0.62, smoothstep(0.52, 0.80, Coulure) * 0.6);
C *= 1.0 - 0.45 * max(Trait.x, 0.6 * Trait.y);
return C * lerp(1.0, 0.62, Eau);
"""


def make_ground():
    mat = new_material("M_Sol")
    mat.set_editor_property("tangent_space_normal", False)
    world, color, time = common(mat)
    sources = {
        "WP": (world, ""), "VC": (color, ""), "VA": (color, "A"),
        "Tread": (node(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 300, coordinate_index=1), ""),
        "State": (node(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 420, coordinate_index=2), ""),
        "Eau": (scalar(mat, "Eau", 0.0, 520), ""),
    }
    out(custom(mat, GROUND_COLOR, FLOAT3, sources, 0), unreal.MaterialProperty.MP_BASE_COLOR)
    out(custom(mat, GROUND_ROUGH, FLOAT1, sources, 250), unreal.MaterialProperty.MP_ROUGHNESS)
    more = dict(sources)
    more["VN"] = (node(mat, unreal.MaterialExpressionVertexNormalWS, -1000, 600), "")
    more["Pluie"] = (scalar(mat, "Pluie", 0.0, 640), "")
    more["Temps"] = (time, "")
    out(custom(mat, GROUND_NORMAL, FLOAT3, more, 500), unreal.MaterialProperty.MP_NORMAL)
    finish(mat, "M_Sol")


def make_water():
    mat = new_material("M_Riviere")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_SINGLE_LAYER_WATER)
    mat.set_editor_property("tangent_space_normal", False)
    world, color, time = common(mat)
    water = scalar(mat, "Eau", 0.0, 520)
    sources = {
        "WP": (world, ""), "VC": (color, ""), "Temps": (time, ""), "Eau": (water, ""),
        "UV": (node(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 300, coordinate_index=0), ""),
        "Jeep": (node(mat, unreal.MaterialExpressionVectorParameter, -900, 800, parameter_name="Jeep",
                      default_value=unreal.LinearColor(0, 0, 0, 0)), "RGBA"),
    }
    foam = custom(mat, WATER_FOAM, FLOAT1, sources, 0)
    more = dict(sources)
    more["Pluie"] = (scalar(mat, "Pluie", 0.0, 640), "")
    more["VN"] = (node(mat, unreal.MaterialExpressionVertexNormalWS, -1000, 420), "")
    out(custom(mat, WATER_NORMAL, FLOAT3, more, 300), unreal.MaterialProperty.MP_NORMAL)
    look = {key: sources[key] for key in ("WP", "VC", "Temps", "Eau", "UV")}
    look["Ecume"] = (foam, "")
    out(custom(mat, WATER_COLOR, FLOAT3, look, 500), unreal.MaterialProperty.MP_BASE_COLOR)
    out(custom(mat, "return lerp(0.05 + 0.17 * saturate(length(fwidth(WP)) / 100.0 / 0.30), 0.62, Ecume);", FLOAT1, {"Ecume": (foam, ""), "WP": (world, "")}, 620), unreal.MaterialProperty.MP_ROUGHNESS)
    out(custom(mat, "return Ecume * 0.96;", FLOAT1, {"Ecume": (foam, "")}, 700), unreal.MaterialProperty.MP_OPACITY)
    # Les bouillons montent et descendent vraiment.
    moving = {key: sources[key] for key in ("VC", "Temps", "Eau", "UV")}
    out(custom(mat, EAU + "return float3(0, 0, 22.0 * Blanc * (E.Coule(Q, V, float2(0.5, 0.95), Temps, 0.0) - 0.5));", FLOAT3, moving, 760), unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    # Couleur de l'eau, par cm. De l'eau claire de montagne : on voit le lit, et les creux sont plus sombres. En crue, plus grise et plus trouble, jamais brune.
    volume = node(mat, unreal.MaterialExpressionSingleLayerWaterMaterialOutput, 200, 900)
    PINS = [str(name) for name in LIB.get_material_expression_input_names(volume)]
    unreal.log("Entrees de l'eau : " + str(PINS))
    link(custom(mat, "return lerp(float3(0.00038, 0.00046, 0.00047), float3(0.0105, 0.0118, 0.0108), saturate(Eau * 1.2));", FLOAT3, {"Eau": (water, "")}, 820),
         "", volume, PINS[0])
    link(custom(mat, "return lerp(float3(0.0034, 0.0024, 0.0025), float3(0.0085, 0.0068, 0.0078), saturate(Eau * 1.2));", FLOAT3, {"Eau": (water, "")}, 940),
         "", volume, PINS[1])
    finish(mat, "M_Riviere")


def make_rain():
    mat = new_material("M_Pluie")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    # La nuit, les gouttes ne brillent pas toutes seules.
    out(custom(mat, "return float3(0.42, 0.46, 0.50) * Lumiere;", FLOAT3, {"Lumiere": (scalar(mat, "Lumiere", 1.0, 0), "")}, 0), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 200, r=0.22), unreal.MaterialProperty.MP_OPACITY)
    finish(mat, "M_Pluie")


def make_far():
    mat = new_material("M_Lointain")
    mat.set_editor_property("tangent_space_normal", False)
    world, _, _ = common(mat, wrapped=False)
    FLOAT2 = unreal.CustomMaterialOutputType.CMOT_FLOAT2
    near = custom(mat, FAR_PLACE + "return Precis;", FLOAT2, {"WP": (world, "")}, -400)
    wide = custom(mat, FAR_PLACE + "return Large;", FLOAT2, {"WP": (world, "")}, -250)
    sources = {
        "WP": (world, ""),
        "PC": (picture(mat, "Couleurs", near, 0, True), "RGB"), "PN": (picture(mat, "Normales", near, 200, False), "RGB"),
        "LC": (picture(mat, "PourtourCouleurs", wide, 400, True), "RGB"), "LN": (picture(mat, "PourtourNormales", wide, 600, False), "RGB"),
        "Eau": (scalar(mat, "Eau", 0.0, 820), ""),
    }
    out(custom(mat, FAR_COLOR, FLOAT3, sources, 0), unreal.MaterialProperty.MP_BASE_COLOR)
    out(custom(mat, FAR_NORMAL, FLOAT3, sources, 300), unreal.MaterialProperty.MP_NORMAL)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 500, r=0.93), unreal.MaterialProperty.MP_ROUGHNESS)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 600, r=0.25), unreal.MaterialProperty.MP_SPECULAR)
    finish(mat, "M_Lointain")


def make_tree():
    mat = new_material("M_Arbre")
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    color = node(mat, unreal.MaterialExpressionVertexColor, -1000, 0)
    luck = node(mat, unreal.MaterialExpressionPerInstanceRandom, -1000, 200)
    out(custom(mat, "return pow(abs(VC), 2.2) * lerp(float3(1.30, 1.45, 1.40), float3(2.55, 2.20, 1.60), Hasard);", FLOAT3, {"VC": (color, ""), "Hasard": (luck, "")}, 0), unreal.MaterialProperty.MP_BASE_COLOR)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 300, r=0.95), unreal.MaterialProperty.MP_ROUGHNESS)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 400, r=0.15), unreal.MaterialProperty.MP_SPECULAR)
    finish(mat, "M_Arbre")


def make_stone():
    # Chaque pierre porte la couleur de la photo a son endroit.
    mat = new_material("M_Pierre")
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    shade = node(mat, unreal.MaterialExpressionVertexColor, -1000, 0)
    own = [node(mat, unreal.MaterialExpressionPerInstanceCustomData, -1000, 150 + 100 * i, data_index=i, const_default_value=0.2) for i in range(3)]
    out(custom(mat, "return float3(R, V, B) * VC.r;", FLOAT3, {"VC": (shade, ""), "R": (own[0], ""), "V": (own[1], ""), "B": (own[2], "")}, 0), unreal.MaterialProperty.MP_BASE_COLOR)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 300, r=0.92), unreal.MaterialProperty.MP_ROUGHNESS)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 400, r=0.25), unreal.MaterialProperty.MP_SPECULAR)
    finish(mat, "M_Pierre")


def make_lake():
    mat = new_material("M_Lac")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_SINGLE_LAYER_WATER)
    mat.set_editor_property("tangent_space_normal", False)
    world, color, time = common(mat)
    rain = scalar(mat, "Pluie", 0.0, 640)
    sources = {"WP": (world, ""), "Temps": (time, ""), "Pluie": (rain, "")}
    out(custom(mat, LAKE_NORMAL, FLOAT3, sources, 0), unreal.MaterialProperty.MP_NORMAL)
    out(node(mat, unreal.MaterialExpressionConstant3Vector, -300, 300, constant=unreal.LinearColor(0, 0, 0, 1)), unreal.MaterialProperty.MP_BASE_COLOR)
    # Au loin, les rides trop fines pour etre dessinees deviennent un reflet flou, la ou le vent souffle.
    out(custom(mat, VENT + "return lerp(0.045, 0.23, Plaque * saturate(Vu / 2.5)) + 0.10 * Pluie;", FLOAT1, sources, 420), unreal.MaterialProperty.MP_ROUGHNESS)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 520, r=0.0), unreal.MaterialProperty.MP_OPACITY)
    # Par cm. Lac de glacier : le turquoise laiteux de Moiry. Les autres lacs : une eau claire, sombre en profondeur, on voit les pierres du bord. Mer : bleue.
    volume = node(mat, unreal.MaterialExpressionSingleLayerWaterMaterialOutput, 200, 900)
    pins = [str(name) for name in LIB.get_material_expression_input_names(volume)]
    link(custom(mat, "return lerp(lerp(float3(0.00016, 0.00021, 0.00022), float3(0.00065, 0.00290, 0.00340), VC.r), float3(0.00015, 0.00060, 0.00120), VC.g);", FLOAT3, {"VC": (color, "")}, 820),
         "", volume, pins[0])
    link(custom(mat, "return lerp(lerp(float3(0.0034, 0.0024, 0.0025), float3(0.0190, 0.0048, 0.0039), VC.r), float3(0.0060, 0.0022, 0.0013), VC.g);", FLOAT3, {"VC": (color, "")}, 940),
         "", volume, pins[1])
    finish(mat, "M_Lac")


def make_concrete():
    mat = new_material("M_Beton")
    uv = node(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 0, coordinate_index=0)
    out(custom(mat, CONCRETE, FLOAT3, {"UV": (uv, ""), "Eau": (scalar(mat, "Eau", 0.0, 300), "")}, 0), unreal.MaterialProperty.MP_BASE_COLOR)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 300, r=0.9), unreal.MaterialProperty.MP_ROUGHNESS)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 400, r=0.3), unreal.MaterialProperty.MP_SPECULAR)
    finish(mat, "M_Beton")


wanted = os.environ.get("OFFROAD_MATERIALS", "ground water concrete rain far lake tree stone").split()
for name, make in (("ground", make_ground), ("water", make_water), ("concrete", make_concrete), ("rain", make_rain),
                   ("far", make_far), ("lake", make_lake), ("tree", make_tree), ("stone", make_stone)):
    if name in wanted:
        make()
