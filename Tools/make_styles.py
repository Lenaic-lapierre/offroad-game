# Fabrique les materiaux des deux styles, realiste et cartoon, dans Content/Styles.
# Lancer Tools/make-styles.sh, pas ce fichier directement. Le style photorealiste demande Content/Decor (Tools/make-decor.sh).
import os
import sys
import unreal

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import materials_common
from materials_common import *

materials_common.FOLDER = "/Game/Styles"
FLOAT2 = unreal.CustomMaterialOutputType.CMOT_FLOAT2
FLOAT4 = unreal.CustomMaterialOutputType.CMOT_FLOAT4

# --- Ou suis-je, et qu'y a-t-il ici ? Commun a tous les sols, de pres et de loin -----------------------------
# WP : position en cm modulo 512 m, pour le detail. AP : position entiere. W : part de pierrier, roche, neige, foret.
# Un cours d'eau vu de loin : la carte dit ou il passe, la pente dit s'il est blanc. De pres, la vraie eau le recouvre.
AU_LOIN = """
float Cours = 0.0;
float3 Filet = 0;
if (Loin > 250.0 && Dedans > 0.0)
{
	Cours = saturate(1.9 * Texture2DSampleLevel(Torrents, TorrentsSampler, L.Precis(P), max(0.0, log2(Vu / 4.0) - 0.7)).r) * Dedans * smoothstep(250.0, 700.0, Loin);
	float Raide = sqrt(saturate(1.0 - Relief0.z * Relief0.z)) / max(Relief0.z, 0.1);
	Filet = lerp(float3(0.085, 0.112, 0.122), float3(0.62, 0.65, 0.665), smoothstep(0.05, 0.24, Raide + 0.10 * (B.Fbm(P / 23.0) - 0.5)));
}
"""

LIEU = NOISE + """
struct FLieu
{
	float Hasard(float2 P) { P = frac(P * float2(0.1031, 0.1130)); P += dot(P, P.yx + 33.33); return frac((P.x + P.y) * P.x * 7.13); }
	float2 Precis(float2 P) { return (float2(P.y - @MinY, P.x - @MinX) / @StepM + 0.5) / float2(@SideY, @SideX); }
	float2 Large(float2 P) { return (float2(P.y - @OuterMinY, P.x - @OuterMinX) / @OuterStepM + 0.5) / float2(@OuterY, @OuterX); }
	// Des cailloux ou des cimes : x distance au plus proche, y au suivant, z numero.
	float3 Cases(float2 P)
	{
		float2 I = floor(P), F = frac(P);
		float A = 9, C = 9, N = 0;
		for (int X = -1; X <= 1; ++X)
		{
			for (int Y = -1; Y <= 1; ++Y)
			{
				float2 D = float2(X, Y), H = float2(Hasard(I + D), Hasard(I + D + 57.3));
				float2 R = D + 0.12 + 0.76 * H - F;
				float L = length(R);
				if (L < A) { C = A; A = L; N = Hasard(I + D + 11.9); } else if (L < C) { C = L; }
			}
		}
		return float3(A, C, N);
	}
};
FLieu L;
float2 P = AP.xy / 100.0, PF = WP.xy / 100.0;
float Haut = AP.z / 100.0 + @GarageAltM;
float Vu = clamp(length(fwidth(PF)), 0.0005, 400.0);
if (Vu > 100.0) { Vu = length(fwidth(P)); }
float Loin = length(AP - Oeil) / 100.0;
float2 Tordu = P + (float2(B.Fbm(P / 7.0), B.Fbm(P / 7.0 + 31.7)) - 0.5) * 7.0 * saturate(3.0 - Vu);
float2 Bords = min(P - float2(@MinX, @MinY), float2(@MaxX, @MaxY) - P);
float Dedans = saturate(min(Bords.x, Bords.y) / 90.0);
float4 W = lerp(Texture2DSampleLevel(PourtourSols, PourtourSolsSampler, L.Large(Tordu), max(0.0, log2(Vu / 32.0))),
	Texture2DSampleLevel(Sols, SolsSampler, L.Precis(Tordu), max(0.0, log2(Vu / 4.0)) + Lisse), Dedans);
float2 Plat = lerp(Texture2DSampleLevel(PourtourNormales, PourtourNormalesSampler, L.Large(P), max(0.0, log2(Vu / 32.0))).xy,
	Texture2DSampleLevel(Normales, NormalesSampler, L.Precis(P), max(0.0, log2(Vu / 4.0)) + Lisse).xy, Dedans) * 2.0 - 1.0039;
float3 Relief0 = normalize(float3(Plat, sqrt(saturate(1.0 - dot(Plat, Plat)))));
float3 Base = lerp(Relief0, normalize(VN), Pres);
float Chemin = lerp(Texture2DSampleLevel(Pistes, PistesSampler, L.Precis(P), max(0.0, log2(Vu / 4.0))).r * Dedans, Voie.x, Pres);
// Voie.y sous zero : du beton, d'autant plus marque que la route est vieille.
// Le bord d'un passage boueux n'est jamais droit.
float Boue = saturate(max(0.0, Voie.y) * lerp(0.15, 1.85, saturate((B.Fbm(PF / 1.4 + 77.0) - 0.5) * 2.2 + 0.5))) * Pres;
// La dalle de beton : numero de 0 a 7, distance depuis son joint, position en travers.
float Rang = floor((Dalle.y + 4.0) / 8.0), Depuis = floor(Dalle.x / 5.0);
float Num = Rang + Depuis - 8.0 * floor((Rang + Depuis) / 8.0), Fs = Dalle.x - 5.0 * Depuis, Travers = Dalle.y - 8.0 * Rang;
// Un sentier de foret : terre noire et aiguilles, presque pas de cailloux.
// De loin, le vert de la carte dit la terre de foret jusqu'a la moitie, et le beton au maximum.
float Genre = Texture2DSampleLevel(Pistes, PistesSampler, L.Precis(P), max(0.0, log2(Vu / 4.0))).g * Dedans;
float Terreau = saturate(lerp(saturate(Genre / 0.45) * saturate((0.62 - Genre) / 0.10), VR, Pres));
float Beton = lerp(smoothstep(0.60, 0.90, Genre), smoothstep(0.20, 0.40, -Voie.y + (B.Value(PF / 0.11) - 0.5) * 0.22 * saturate(1.5 - Vu * 20.0)), Pres);
float Vieux = lerp(0.35, saturate((-Voie.y - 0.55) / 0.45), Pres);
float Creux = Etat.y * Pres;
// Les flaques. Etang.x : de combien l'eau recouvre le sol quand le creux est plein. Etang.y : profondeur du creux.
// Le meme calcul que offroad::PoolDropM (Pools.h) : ce que l'on voit est ce que les roues touchent.
float Parti = 1.0 - Flaques;
float Eaux = Pres > 0.5 ? Etang.x - Parti * (Etang.y + 0.03 * Parti) : -1.0;
float Rive = smoothstep(-0.06, 0.0, Eaux);
float Mouille = saturate(lerp(0.15, VA, Pres) + Eau * 0.5);
// Les ornieres et les creux restent humides bien apres le reste.
Mouille = saturate(max(Mouille, max(0.85 * Rive, 0.80 * sqrt(Flaques) * saturate(Boue * 1.6)) * Pres));
struct FOnde
{
	float Sort(float2 P) { P = frac(P * float2(0.1031, 0.1130)); P += dot(P, P.yx + 33.33); return frac((P.x + P.y) * P.x * 7.13); }
	// Les ronds des gouttes : chaque case de 20 cm a le sien, qui grandit puis recommence ailleurs.
	float2 Ronds(float2 P, float T)
	{
		float2 N = 0;
		for (int X = -1; X <= 1; ++X)
		{
			for (int Y = -1; Y <= 1; ++Y)
			{
				float2 C = floor(P) + float2(X, Y);
				float K = T + Sort(C), Tour = floor(K), Age = K - Tour;
				float2 D = P - C - float2(Sort(C + Tour * 7.7), Sort(C + Tour * 3.1 + 19.0));
				float L = length(D) + 1e-4, Bord = L - Age * 0.9;
				N += D / L * sin(Bord * 38.0) * smoothstep(0.16, 0.0, abs(Bord)) * (1.0 - Age) * (1.0 - Age);
			}
		}
		return N;
	}
};
FOnde O;
"""

# --- Cartoon : grandes touches de couleur, contours francs, ombres bleutees ------------------------------------
# Le sol n'a jamais deux fois la meme couleur : de grandes plages, puis des taches de quelques metres.
# Le sol, l'herbe et les pierres posees dessus lisent les memes teintes.
TEINTES = """
struct FTeintes
{
	FBruit N;
	float Etale(float V) { return saturate((V - 0.5) * 2.3 + 0.5); }
	// Les pistes : ardoise bleutee, gris, ocre clair, terre rousse.
	float3 Piste(float2 P)
	{
		float T = 0.72 * Etale(N.Fbm(P / 52.0 + 21.0)) + 0.28 * Etale(N.Fbm(P / 7.5 + 3.0));
		float3 C = lerp(float3(0.74, 0.79, 0.88), float3(1.00, 0.99, 0.97), smoothstep(0.12, 0.38, T));
		C = lerp(C, float3(1.17, 1.02, 0.78), smoothstep(0.44, 0.62, T));
		C = lerp(C, float3(1.00, 0.76, 0.57), smoothstep(0.68, 0.90, T));
		return C * lerp(0.80, 1.14, Etale(N.Fbm(P / 19.0 + 47.0)));
	}
	// La terre nue des forets : humus noir, brun, roux, gris brun.
	float3 Terre(float2 P)
	{
		float T = 0.68 * Etale(N.Fbm(P / 34.0 + 63.0)) + 0.32 * Etale(N.Fbm(P / 5.5 + 11.0));
		float3 C = lerp(float3(0.62, 0.62, 0.66), float3(1.00, 0.98, 0.95), smoothstep(0.15, 0.42, T));
		C = lerp(C, float3(1.50, 1.10, 0.80), smoothstep(0.50, 0.68, T));
		return lerp(C, float3(1.30, 1.26, 1.18), smoothstep(0.74, 0.95, T));
	}
	// Le tapis sous les arbres : aiguilles brunes, aiguilles de meleze dorees, feuilles grises, mousse.
	float3 Tapis(float2 P)
	{
		float T = 0.62 * Etale(N.Fbm(P / 27.0 + 5.0)) + 0.38 * Etale(N.Fbm(P / 4.6 + 81.0));
		float3 C = lerp(float3(0.36, 0.40, 0.17), float3(0.40, 0.30, 0.205), smoothstep(0.14, 0.34, T));
		C = lerp(C, float3(0.52, 0.345, 0.205), smoothstep(0.40, 0.55, T));
		C = lerp(C, float3(0.72, 0.445, 0.190), smoothstep(0.60, 0.76, T));
		return lerp(C, float3(0.50, 0.43, 0.35), smoothstep(0.82, 0.96, T));
	}
	// Les pres : trefle frais, herbe ordinaire, herbe seche.
	float3 Herbe(float2 P)
	{
		float T = 0.60 * Etale(N.Fbm(P / 37.0 + 29.0)) + 0.40 * Etale(N.Fbm(P / 8.5 + 55.0));
		return lerp(lerp(float3(0.80, 0.95, 0.76), float3(1.0, 1.0, 1.0), smoothstep(0.15, 0.42, T)), float3(1.15, 1.04, 0.76), smoothstep(0.55, 0.88, T));
	}
};
FTeintes Te;
"""

HERBE_CARTOON = """
float Net = saturate(1.6 - Vu / 1.2);
// L'herbe : trois tons, poses comme au pinceau.
float2 Vague = float2(B.Fbm(P / 13.0 + 3.0), B.Fbm(P / 13.0 + 61.0)) * 9.0;
float2 T2 = float2(dot(P + Vague, float2(0.82, 0.57)), dot(P + Vague, float2(-0.57, 0.82)));
float Brosse = lerp(0.5, B.Fbm(T2 * float2(0.30, 1.25)), Net);
float Ton = 0.46 * B.Fbm(P / 64.0) + 0.28 * B.Fbm(P / 15.0 + 9.0) + 0.26 * Brosse;
float3 Herbe = lerp(float3(0.070, 0.180, 0.058), float3(0.138, 0.275, 0.072), smoothstep(0.37, 0.46, Ton));
Herbe = lerp(Herbe, float3(0.245, 0.375, 0.098), smoothstep(0.51, 0.62, Ton));
float Alpe = smoothstep(1750.0, 2450.0, Haut + 260.0 * (B.Fbm(P / 90.0 + 40.0) - 0.5));
Herbe = lerp(Herbe, Herbe * float3(1.35, 1.02, 1.05) + float3(0.040, 0.016, 0.006), Alpe * 0.75);
Herbe = lerp(Herbe, float3(0.40, 0.36, 0.115), 0.40 * smoothstep(0.56, 0.70, B.Fbm(P / 38.0 + 77.0)));
"""

SOL_CARTOON = LIEU + TEINTES + HERBE_CARTOON + """
float Bruit = (B.Fbm(P / 2.4) - 0.5) * 0.60 * Net;
float Doux = 0.05 + 0.10 * saturate(Vu / 6.0);
float Cail = smoothstep(0.46 - Doux, 0.46 + Doux, W.r + Bruit);
float Roc = smoothstep(0.46 - Doux, 0.46 + Doux, W.g + Bruit * 0.7 + smoothstep(0.66, 0.56, Relief0.z) * 0.5);
float Blanc = smoothstep(0.46 - Doux, 0.46 + Doux, W.b + Bruit * 0.5);
// La roche : des bancs de pierre, trois tons froids, une arete claire.
float Banc = Haut / 11.0 + (B.Fbm(P / 70.0) - 0.5) * 7.0;
float Fente = B.Fbm(float2((P.x + P.y) / 5.0, Haut / 21.0));
float TonR = 0.42 * B.Value(float2(Banc, 3.7)) + 0.24 * B.Value(float2(Banc * 3.3, 8.1)) + 0.34 * Fente;
float3 Roche = lerp(float3(0.120, 0.122, 0.190), float3(0.235, 0.228, 0.290), smoothstep(0.34, 0.43, TonR));
Roche = lerp(Roche, float3(0.430, 0.400, 0.415), smoothstep(0.55, 0.64, TonR));
Roche = lerp(Roche, Roche * float3(1.18, 1.02, 0.86), smoothstep(0.45, 0.62, B.Fbm(P / 120.0 + 5.0)));
// Le pierrier : des pierres rondes bien separees de pres, des coulees claires de loin.
float2 Gauche = (float2(B.Fbm(PF / 0.4), B.Fbm(PF / 0.4 + 9.0)) - 0.5) * 0.35;
float3 Une = L.Cases((PF + Gauche * 0.5) / 0.34), Deux = L.Cases((PF + Gauche) / 0.95 + 4.0);
float NetU = saturate(1.5 - Vu * 14.0), NetD = saturate(1.5 - Vu * 5.0);
float Grosse = step(0.45, Deux.z) * smoothstep(0.52, 0.44, Deux.x);
float RondU = lerp(0.72, smoothstep(0.62, 0.20, Une.x), NetU), RondD = smoothstep(0.50, 0.12, Deux.x);
float Joint = lerp(RondU, 0.35 + 0.65 * RondD, Grosse * NetD);
float Gros = lerp(0.72, lerp(0.62, 0.62 + 0.38 * smoothstep(0.55, 0.40, Deux.x), step(0.45, Deux.z)), NetD);
float Coulee = B.Fbm(P / 26.0 + 3.0);
float3 Pierre = lerp(float3(0.330, 0.325, 0.380), float3(0.520, 0.490, 0.490), lerp(0.5, lerp(Une.z, Deux.z, Grosse), NetU));
Pierre = lerp(float3(0.235, 0.235, 0.295), Pierre, smoothstep(0.15, 0.55, Joint)) * lerp(0.92, 1.12, smoothstep(0.55, 0.85, Joint)) * lerp(0.86, 1.10, Gros)
	* (1.0 + 0.55 * clamp((L.Cases((PF + Gauche + float2(-0.10, -0.08)) / 0.95 + 4.0).x - Deux.x) * 4.0, -0.6, 0.6) * Grosse * NetD + 0.40 * clamp((L.Cases((PF + Gauche * 0.5 + float2(-0.045, -0.035)) / 0.34).x - Une.x) * 4.0, -0.6, 0.6) * (1.0 - Grosse) * NetU) * lerp(0.84, 1.14, smoothstep(0.38, 0.62, Coulee));
// La neige, aux ombres bleues.
float Congere = smoothstep(0.40, 0.60, 0.6 * B.Fbm(P / 48.0) + 0.4 * lerp(0.5, B.Fbm(P / 9.0), saturate(2.0 - Vu / 4.0)));
float3 Neige = lerp(float3(0.600, 0.760, 0.960), float3(0.890, 0.945, 1.000), Congere);
// Sous les arbres, puis la foret vue de loin : des cimes rondes.
float3 Cime = L.Cases(P / 8.5);
float Bombe = lerp(0.45, saturate(1.0 - Cime.x * 1.25), saturate(1.4 - Vu / 5.0));
float3 Bois = lerp(float3(0.020, 0.085, 0.066), float3(0.075, 0.205, 0.075), Bombe) * lerp(0.80, 1.25, lerp(0.5, Cime.z, saturate(1.4 - Vu / 5.0)));
Bois = lerp(Bois, float3(0.30, 0.27, 0.05) * lerp(0.5, 1.1, Bombe), 0.75 * step(0.92, Cime.z) * smoothstep(1650.0, 1950.0, Haut) * saturate(1.4 - Vu / 5.0));
float Cimes = smoothstep(1050.0, 1300.0, Loin) * smoothstep(0.22, 0.42, W.a);
float3 C = lerp(Herbe, Herbe * float3(0.50, 0.62, 0.78), 0.75 * smoothstep(0.15, 0.6, W.a));
C = lerp(C, Pierre, Cail);
C = lerp(C, Roche, Roc);
C = lerp(C, Bois, Cimes);
C = lerp(C, Neige, Blanc);
// Le chemin : terre chaude, bord plus sombre, quelques galets.
float Trace = smoothstep(0.34, 0.46, Chemin + (B.Fbm(P / 1.3) - 0.5) * 0.45 * Net);
float Bande = smoothstep(0.50, 0.85, Chemin);
float3 Terre = lerp(float3(0.300, 0.190, 0.095), float3(0.560, 0.385, 0.205), Bande) * lerp(0.88, 1.12, smoothstep(0.42, 0.58, B.Fbm(P / 3.1 + 50.0)));
float3 Galet = L.Cases(PF / 0.52 + 21.0);
Terre = lerp(Terre, float3(0.620, 0.540, 0.440), 0.55 * step(0.84, Galet.z) * smoothstep(0.30, 0.24, Galet.x + (Trace - 0.5) * 0.02) * saturate(1.5 - Vu * 12.0));
Terre = lerp(Terre, lerp(float3(0.120, 0.070, 0.040), float3(0.215, 0.130, 0.070), Bande) * lerp(0.80, 1.20, smoothstep(0.42, 0.58, B.Fbm(P / 1.9 + 50.0))), Terreau);
Terre = lerp(Terre, float3(0.180, 0.105, 0.055) * lerp(1.0, 0.5, Terreau), saturate(Boue * 1.4));
Terre *= lerp(float3(1, 1, 1), lerp(Te.Piste(P), Te.Terre(P), Terreau), 0.6);
if (Beton > 0.0)
{
	float3 Gris = lerp(float3(0.430, 0.430, 0.445), float3(0.600, 0.590, 0.570), L.Hasard(float2(Num, 3.7))) * lerp(0.90, 1.08, smoothstep(0.42, 0.58, B.Fbm(P / 1.6 + 9.0))) * lerp(1.0, 0.84, Vieux);
	float3 Fele = L.Cases(PF / 1.2);
	Gris *= 1.0 - 0.45 * saturate(1.6 - Vu * 14.0) * max(smoothstep(0.045, 0.020, min(Fs, 5.0 - Fs)), smoothstep(0.05, 0.02, Fele.y - Fele.x) * step(1.0 - 0.6 * Vieux, L.Hasard(floor(PF / 2.3))));
	Terre = lerp(Terre, Gris, Beton);
}
C = lerp(C, Terre, Trace);
// Les traces des roues.
C = lerp(C, float3(0.205, 0.125, 0.065), saturate(abs(Creux) / 0.022) * 0.9);
C *= lerp(1.0, 0.62, smoothstep(0.45, 0.95, Mouille));
Rugueux = 0.95;
Luisant = 0.05;
// Une flaque : le ciel en aplat, un bord clair.
float Bassin = smoothstep(0.0, 0.006, Eaux + (B.Fbm(PF / 0.5) - 0.5) * 0.02);
C = lerp(C, lerp(float3(0.330, 0.420, 0.470), lerp(float3(0.150, 0.235, 0.300), float3(0.120, 0.150, 0.150), Terreau), smoothstep(0.012, 0.022, Eaux)), Bassin);
Rugueux = lerp(Rugueux, 0.25, Bassin);
float3 N = normalize(lerp(Base, float3(0, 0, 1), 0.25 * (1.0 - Roc) * (1.0 - Cimes)));
float2 Bosse = float2(0, 0);
if (Roc > 0.01 && Vu < 6.0) { float E = 0.8; Bosse = Roc * 0.9 * saturate(1.5 - Vu / 4.0) * float2(Fente - B.Fbm(float2((P.x + E + P.y) / 5.0, Haut / 21.0)), Fente - B.Fbm(float2((P.x + P.y + E) / 5.0, Haut / 21.0))) / E * 3.0; }
Pente = normalize(lerp(N + float3(Bosse, 0), float3(0, 0, 1), Bassin));
return C;
"""

# --- Realiste : des scans, melanges selon leur hauteur -----------------------------------------------------------
SOL_REEL = LIEU + TEINTES + """
struct FCouche { float3 C; float H; float2 N; float R; float O; };
struct FScan
{
	FCouche Lire(Texture2DArray TC, Texture2DArray TR, SamplerState S, float2 UV, float Num, float2 DX, float2 DY)
	{
		float4 A = TC.SampleGrad(S, float3(UV, Num), DX, DY), D = TR.SampleGrad(S, float3(UV, Num), DX, DY);
		FCouche F; F.C = A.rgb; F.H = A.a; F.N = D.rg * 2.0 - 1.0; F.R = D.b; F.O = D.a; return F;
	}
	// Contre la repetition : la photo est posee par plaques de quelques metres, chacune tournee et decalee au hasard.
	// Au bord de deux plaques, les pierres les plus hautes gagnent : aucune n'est coupee net.
	float2 OA, OD; int RA, RD; float T;
	float Sort(float2 P) { P = frac(P * float2(0.1031, 0.1130)); P += dot(P, P.yx + 33.33); return frac((P.x + P.y) * P.x * 7.13); }
	float2 Tourner(float2 V, int R) { return R == 0 ? V : R == 1 ? float2(-V.y, V.x) : R == 2 ? -V : float2(V.y, -V.x); }
	void Placer(float K)
	{
		float I = floor(K), J = I + 1.0;
		OA = 4.0 * float2(Sort(float2(I * 37.3 + 11.0, I * 17.9 + 5.0)), Sort(float2(I * 23.1 + 3.0, I * 41.7 + 29.0)));
		OD = 4.0 * float2(Sort(float2(J * 37.3 + 11.0, J * 17.9 + 5.0)), Sort(float2(J * 23.1 + 3.0, J * 41.7 + 29.0)));
		RA = (int)(4.0 * Sort(float2(I * 13.7 + 7.0, I * 5.3 + 61.0))); RD = (int)(4.0 * Sort(float2(J * 13.7 + 7.0, J * 5.3 + 61.0)));
		T = smoothstep(0.34, 0.66, K - I);
	}
	float2 Parts(float HA, float HD)
	{
		float A = HA + 1.0 - T, D = HD + T, M = max(A, D) - 0.18;
		float2 W = max(float2(A, D) - M, 0.0);
		return W / (W.x + W.y);
	}
	float Haut(Texture2DArray TC, SamplerState S, float2 UV, float Num, float2 DX, float2 DY)
	{
		float HA = 0.0, HD = 0.0;
		[branch] if (T < 0.999) { HA = TC.SampleGrad(S, float3((Tourner(UV, RA) + OA) / 4.0, Num), Tourner(DX, RA) / 4.0, Tourner(DY, RA) / 4.0).a; }
		[branch] if (T > 0.001) { HD = TC.SampleGrad(S, float3((Tourner(UV, RD) + OD) / 4.0, Num), Tourner(DX, RD) / 4.0, Tourner(DY, RD) / 4.0).a; }
		if (T <= 0.001) { return HA; }
		if (T >= 0.999) { return HD; }
		return dot(Parts(HA, HD), float2(HA, HD));
	}
	FCouche LirePlaques(Texture2DArray TC, Texture2DArray TR, SamplerState S, float2 UV, float Num, float2 DX, float2 DY)
	{
		FCouche A = (FCouche)0, D = (FCouche)0;
		[branch] if (T < 0.999) { A = Lire(TC, TR, S, (Tourner(UV, RA) + OA) / 4.0, Num, Tourner(DX, RA) / 4.0, Tourner(DY, RA) / 4.0); A.N = Tourner(A.N, (4 - RA) % 4); }
		[branch] if (T > 0.001) { D = Lire(TC, TR, S, (Tourner(UV, RD) + OD) / 4.0, Num, Tourner(DX, RD) / 4.0, Tourner(DY, RD) / 4.0); D.N = Tourner(D.N, (4 - RD) % 4); }
		if (T <= 0.001) { return A; }
		if (T >= 0.999) { return D; }
		return Fondre(A, D, Parts(A.H, D.H).y);
	}
	FCouche Fondre(FCouche A, FCouche D, float T) { A.C = lerp(A.C, D.C, T); A.H = lerp(A.H, D.H, T); A.N = lerp(A.N, D.N, T); A.R = lerp(A.R, D.R, T); A.O = lerp(A.O, D.O, T); return A; }
};
FScan K;
#define SCAN(UV, NUM, TAILLE) K.Lire(Couleurs, Reliefs, CouleursSampler, (UV) / (TAILLE), NUM, GX / (TAILLE), GY / (TAILLE))
#define HAUTEUR(UV) K.Haut(Couleurs, CouleursSampler, UV, NumH, GX, GY)
#define PLAQUES(UV, NUM) K.LirePlaques(Couleurs, Reliefs, CouleursSampler, UV, NUM, GX, GY)
float3 VX = ddx(WP) / 100.0, VY = ddy(WP) / 100.0;
// WP recommence tous les 512 m : de loin, ces sauts faisaient scintiller les montagnes. La position entiere suffit alors.
if (Loin > 60.0) { VX = ddx(AP) / 100.0; VY = ddy(AP) / 100.0; }
if (dot(abs(VX), 1) > 400.0) { VX = 0; }
if (dot(abs(VY), 1) > 400.0) { VY = 0; }
float2 GX = VX.xy, GY = VY.xy;
float Recul = saturate((Loin - 25.0) / 110.0), Tres = saturate((Loin - 250.0) / 900.0);
float Grand = B.Fbm(P / 85.0), Moyen = B.Fbm(P / 19.0 + 9.0), Petit = lerp(0.5, B.Fbm(P / 3.3), saturate(2.0 - Vu));
float Bruit = (Petit - 0.5) * 0.7 + (Moyen - 0.5) * 0.35;
float Cail = saturate((W.r + Bruit * 0.8 - 0.30) / 0.4), Blanc = saturate((W.b + Bruit * 0.6 - 0.32) / 0.36);
float Roc = saturate((W.g + Bruit * 0.6 + smoothstep(0.70, 0.55, Relief0.z) * 0.6 - 0.32) / 0.36);
// Le pre alpin : vert tendre en bas, jaune et ras en haut.
float Alpe = smoothstep(1700.0, 2500.0, Haut + 400.0 * (Grand - 0.5));
FCouche F = SCAN(PF, 0.0, 2.0);
FCouche Ras = SCAN(PF, 1.0, 4.0);
F = K.Fondre(F, Ras, saturate(smoothstep(0.52, 0.72, Moyen + 0.18 * Alpe) * 0.8) * saturate(0.4 + Ras.H));
if (Recul > 0.0) { FCouche Air = SCAN(PF, 8.0, 32.0); Air.C = lerp(Air.C, dot(Air.C, float3(0.3, 0.6, 0.1)) * float3(0.95, 1.12, 0.52), 0.6); F = K.Fondre(F, Air, 0.55 * Recul); }
float Clair = dot(F.C, float3(0.30, 0.59, 0.11));
float3 Vert = lerp(float3(0.58, 1.00, 0.42), float3(0.92, 0.99, 0.49), saturate(0.60 * Alpe + 1.2 * (Grand - 0.42)));
Vert = lerp(dot(Vert, float3(0.3, 0.6, 0.1)), Vert, 0.86);
F.C = lerp(F.C, Clair * Vert, 0.72) * lerp(0.54, 0.76, Moyen) * lerp(0.84, 1.10, Petit) * Te.Herbe(P);
F.R = max(F.R, 0.75);
// Au-dela de l'herbe dessinee, les touffes continuent en trompe-l'oeil : bombees, claires dessus, sombres entre elles.
float Touffu = smoothstep(20.0, 42.0, Loin) * saturate(1.7 - Vu * 4.5) * lerp(1.0, 0.35, saturate(2.2 * dot(normalize(Oeil - AP), Base) - 0.9));
if (Touffu > 0.0)
{
	float2 Q = (PF + (float2(B.Value(PF / 0.5), B.Value(PF / 0.5 + 23.0)) - 0.5) * 0.45) / 0.60;
	float3 Une = L.Cases(Q);
	float2 Penche = float2(L.Cases(Q + float2(0.25, 0)).x - Une.x, L.Cases(Q + float2(0, 0.25)).x - Une.x);
	F.C *= lerp(1.0, lerp(1.15, 0.66, smoothstep(0.10, 0.75, Une.x)) * lerp(0.84, 1.16, Une.z), 0.80 * Touffu);
	F.N += Penche * 1.1 * Touffu;
}
// Sous les arbres.
float Ombrage = smoothstep(0.15, 0.55, W.a + Bruit * 0.3);
if (Ombrage > 0.0)
{
	FCouche Sous = SCAN(PF, 6.0, 4.0);
	// Le long d'un sentier de foret : un tapis d'aiguilles brunes, avec des plaques de mousse et d'herbe.
	float Tapis = Terreau * smoothstep(0.62, 0.42, Moyen + 0.30 * (Petit - 0.5));
	Sous.C = lerp(Sous.C * lerp(float3(0.44, 0.48, 0.34), float3(0.26, 0.40, 0.19), max(Recul, 0.4)), dot(Sous.C, float3(0.3, 0.5, 0.2)) * Te.Tapis(P), 0.92 * Tapis);
	// Ailleurs sous les arbres aussi, le sol change de ton.
	Sous.C *= lerp(lerp(float3(1, 1, 1), Te.Tapis(P) * float3(2.0, 2.9, 4.6), 0.55), float3(1, 1, 1), Tapis) * float3(0.86, 0.98, 1.04);
	F = K.Fondre(F, Sous, Ombrage * saturate(0.35 + Petit * 0.7 + 0.8 * Tapis));
}
// Les cailloux ressortent : le regard descend dans la photo jusqu'a toucher une pierre. Puis on remonte vers le soleil, pour l'ombre.
float2 PC = PF;
float Ombre = 1.0;
K.Placer(6.0 * B.Value(P / 8.0) + 23.0 * B.Value(P / 70.0 + 13.0));
float Pres2 = Pres * saturate((26.0 - Loin) / 10.0) * saturate(max(Chemin * 1.6 - 0.5, Cail)) * (1.0 - saturate(Boue * 1.2)) * (1.0 - Beton);
if (Pres2 > 0.02)
{
	float NumH = Chemin > 0.45 ? 7.0 : 3.0, Epais = (Chemin > 0.45 ? 0.055 * (1.0 - 0.8 * Terreau) : 0.085) * Pres2;
	float3 NV = normalize(VN), Vers = normalize(AP - Oeil);
	float Plonge = max(0.16, -dot(Vers, NV));
	float2 Glisse = (Vers + NV * Plonge).xy / Plonge * Epais;
	int Pas = (int)lerp(20.0, 9.0, saturate(Plonge * 1.3));
	float Un = 1.0 / Pas, Prof = 0.0, Avant = 0.0, Creuse = 1.0 - HAUTEUR(PF), CreuseAvant = Creuse;
	[loop] for (int I = 0; I < Pas && Prof < Creuse; ++I) { Avant = Prof; CreuseAvant = Creuse; Prof += Un; Creuse = 1.0 - HAUTEUR(PF + Glisse * Prof); }
	float Coupe = saturate((CreuseAvant - Avant) / max(1e-4, (CreuseAvant - Avant) + (Prof - Creuse)));
	Prof = lerp(Avant, Prof, Coupe);
	PC = PF + Glisse * Prof;
	float Monte = max(0.20, dot(Soleil, NV));
	float2 Fuite = (Soleil - NV * Monte).xy / Monte * Epais;
	float Ici = 1.0 - Prof, Cache = 0.0;
	[loop] for (int J = 1; J <= 6; ++J) { float M = J / 6.0; M *= M; Cache = max(Cache, (HAUTEUR(PC + Fuite * M * (1.0 - Ici + 0.15)) - Ici - M * (1.0 - Ici + 0.15)) * (1.15 - 0.6 * M)); }
	Ombre = lerp(1.0, 0.42, saturate(Cache * 7.0) * Pres2) * lerp(1.0, lerp(0.62, 1.08, Ici), Pres2);
}
// Le pierrier : gros blocs et gravier.
if (Cail > 0.0)
{
	FCouche Blocs = PLAQUES(PC, 3.0), Fins = SCAN(PF, 2.0, 8.0);
	Fins.C = min(lerp(Fins.C, dot(Fins.C, 0.333), 0.8) * 0.90, 0.30);
	Blocs = K.Fondre(Blocs, Fins, smoothstep(0.42, 0.62, Moyen) * 0.80);
	if (Loin > 40.0) { FCouche Larges = SCAN(PF, 3.0, 16.0); Blocs = K.Fondre(Blocs, Larges, 0.5 * saturate((Loin - 40.0) / 80.0)); }
	Blocs.C = lerp(Blocs.C, dot(Blocs.C, float3(0.3, 0.5, 0.2)), 0.72) * lerp(0.80, 1.20, Grand) * lerp(float3(0.96, 1.0, 1.06), float3(1.06, 1.02, 0.95), Moyen);
	Blocs.C *= Ombre;
	F = K.Fondre(F, Blocs, saturate((Cail * 1.6 - 0.8 + Blocs.H * 0.9 - F.H * 0.3) * 2.2));
}
// La roche, projetee selon trois axes : pas d'etirement dans les falaises.
float3 Axe = pow(abs(Base), 4.0); Axe /= dot(Axe, 1.0);
float3 Pousse = float3(0, 0, 0);
if (Roc > 0.0)
{
	float3 R3 = WP / 100.0;
	float Taille = lerp(8.0, 32.0, Recul), TailleF = 64.0;
	FCouche Dessus = K.Lire(Couleurs, Reliefs, CouleursSampler, R3.xy / Taille, 4.0, VX.xy / Taille, VY.xy / Taille);
	FCouche CoteX = K.Lire(Couleurs, Reliefs, CouleursSampler, float2(R3.y, -R3.z) / Taille, 4.0, float2(VX.y, -VX.z) / Taille, float2(VY.y, -VY.z) / Taille);
	FCouche CoteY = K.Lire(Couleurs, Reliefs, CouleursSampler, float2(R3.x, -R3.z) / Taille, 4.0, float2(VX.x, -VX.z) / Taille, float2(VY.x, -VY.z) / Taille);
	FCouche BancX = K.Lire(Couleurs, Reliefs, CouleursSampler, float2(R3.y, -R3.z) / TailleF, 9.0, float2(VX.y, -VX.z) / TailleF, float2(VY.y, -VY.z) / TailleF);
	FCouche BancY = K.Lire(Couleurs, Reliefs, CouleursSampler, float2(R3.x, -R3.z) / TailleF, 9.0, float2(VX.x, -VX.z) / TailleF, float2(VY.x, -VY.z) / TailleF);
	CoteX = K.Fondre(CoteX, BancX, 0.55); CoteY = K.Fondre(CoteY, BancY, 0.55);
	FCouche R;
	R.C = Dessus.C * Axe.z + CoteX.C * Axe.x + CoteY.C * Axe.y;
	R.H = Dessus.H * Axe.z + CoteX.H * Axe.x + CoteY.H * Axe.y;
	R.R = 0.86; R.O = Dessus.O * Axe.z + CoteX.O * Axe.x + CoteY.O * Axe.y; R.N = 0;
	Pousse = float3(Dessus.N.x, Dessus.N.y, 0) * Axe.z + float3(0, CoteX.N.x, -CoteX.N.y) * Axe.x + float3(CoteY.N.x, 0, -CoteY.N.y) * Axe.y;
	// Du gres rouge au gneiss gris, avec des coulures et un peu de lichen.
	float G = dot(R.C, float3(0.4, 0.4, 0.2));
	float Banc = B.Fbm(float2(Haut / 16.0 + (Grand - 0.5) * 9.0, 2.0));
	R.C = lerp(G * float3(1.02, 1.0, 0.98), R.C, 0.16) * lerp(0.75, 1.75, Banc) * lerp(float3(0.92, 0.97, 1.06), float3(1.12, 1.03, 0.90), Moyen);
	R.C = lerp(R.C, G * float3(0.95, 1.05, 0.55), 0.30 * smoothstep(0.55, 0.75, Petit) * smoothstep(0.35, 0.75, Base.z));
	float Part = saturate((Roc * 1.5 - 0.7 + R.H * 0.8 - F.H * 0.3) * 2.4);
	F = K.Fondre(F, R, Part);
	float Flou = saturate(1.35 - Vu / 3.0);
	Pousse *= Part * Flou;
	if (Loin > 500.0)
	{
		// Les photos ne montrent plus rien a cette distance : des couloirs et des aretes de 40 a 150 m prennent le relais.
		float Creuse = B.Fbm(P / 130.0 + 7.0), Pas = 12.0;
		float2 Couloir = float2(B.Fbm((P + float2(Pas, 0)) / 130.0 + 7.0) - Creuse, B.Fbm((P + float2(0, Pas)) / 130.0 + 7.0) - Creuse) / Pas;
		Pousse -= float3(Couloir, 0) * 26.0 * Part * smoothstep(500.0, 1500.0, Loin) * saturate(1.5 - Vu / 40.0);
	}
}
// La foret vue de loin, au-dela des arbres dessines.
float3 Cime = L.Cases(P / 7.0);
float Cote = saturate(1.4 - Vu / 5.0), Bombe = lerp(0.40, saturate(1.0 - Cime.x * 1.35), Cote);
float Cimes = smoothstep(980.0, 1210.0, Loin) * smoothstep(0.22, 0.42, W.a + 0.95 * (0.6 * B.Fbm(P / 70.0 + 3.0) + 0.4 * B.Fbm(P / 21.0 + 9.0) - 0.5) + 0.30 * (Cime.z - 0.5) * Cote);
float3 Bois = lerp(float3(0.0110, 0.0175, 0.0095), float3(0.042, 0.061, 0.026), Bombe) * lerp(0.75, 1.35, lerp(0.5, Cime.z, Cote)) * lerp(0.85, 1.25, Moyen);
F.C = lerp(F.C, Bois, Cimes);
if (Blanc > 0.0)
{
	FCouche S = SCAN(PF, 5.0, 8.0);
	S.C = lerp(float3(0.74, 0.80, 0.88), float3(0.90, 0.92, 0.95), saturate(S.H + 0.5 * Moyen)); S.R = 0.62; S.N *= 0.6;
	F = K.Fondre(F, S, saturate((Blanc * 1.5 - 0.6 + S.H * 0.5 - F.H * 0.4) * 2.6));
	Pousse *= 1.0 - Blanc;
}
// Le chemin : cailloux et terre, un peu d'herbe au milieu.
if (Chemin > 0.02)
{
	FCouche V = PLAQUES(PC, 7.0);
	V.C *= Ombre;
	// Au loin, les vrais cailloux ne sont plus dessines : la photo prend peu a peu le ton qu'ils donnaient, ombres comprises.
	V.C *= lerp(float3(1, 1, 1), float3(0.80, 0.85, 1.03), smoothstep(13.0, 42.0, Loin) * (1.0 - Terreau));
	V.N *= 1.0 + 0.5 * Pres2;
	V.C = lerp(V.C, dot(V.C, 0.333) * float3(1.10, 1.0, 0.86), 0.55) * 1.12 * lerp(Te.Piste(P), float3(1, 1, 1), 0.5 * Terreau);
	if (Terreau > 0.0)
	{
		// Des aiguilles et des brindilles au bord, la terre nue la ou les roues passent. Quelques pierres percent.
		FCouche H = PLAQUES(PF, 6.0);
		float G = dot(H.C, float3(0.3, 0.5, 0.2));
		H.C = lerp(G * float3(1.10, 0.88, 0.66), H.C, 0.30) * 0.27;
		float3 Nue = lerp(float3(0.019, 0.0120, 0.0075), float3(0.039, 0.0250, 0.0155), saturate(0.55 * Petit + 0.75 * H.H - 0.10));
		float3 Sorte = Te.Terre(P);
		Nue *= Sorte; H.C *= lerp(float3(1, 1, 1), Sorte, 0.75);
		H.C = lerp(H.C, Nue, saturate(0.30 + 2.6 * Boue + 1.6 * (Moyen - 0.5) + 0.8 * (Petit - 0.5)));
		H.R = 0.92; H.N *= 1.25;
		V = K.Fondre(V, H, Terreau * saturate(1.0 - 0.55 * smoothstep(0.80, 0.97, V.H)));
	}
	V.C = lerp(V.C, float3(0.052, 0.036, 0.022) * lerp(1.0, 0.62, Terreau), saturate(Boue * 1.3) * 0.85); V.R = lerp(V.R, 0.45, saturate(Boue) * (1.0 - 0.5 * Terreau));
	F = K.Fondre(F, V, saturate((Chemin * 1.6 - 0.65 + V.H * 0.5 - F.H * 0.3 + (Petit - 0.5) * 0.5) * 2.5));
}
// La route en beton : des dalles de 5 m, chacune son ton. Des joints, des fentes, de la terre au bord, un peu de mousse.
if (Beton > 0.0)
{
	float Bord = min(Fs, 5.0 - Fs), Net = saturate(1.6 - Vu * 15.0);
	float Ton = L.Hasard(float2(Num, 3.7)), Nuage = B.Fbm(P / 1.7 + Num * 3.1), Tache = B.Fbm(P / 0.55 + 8.0);
	FCouche Be = SCAN(PF, 2.0, 1.5);
	float G = dot(Be.C, 0.333);
	Be.C = lerp(float3(0.190, 0.184, 0.171), float3(0.330, 0.318, 0.294), saturate(0.20 + 0.45 * Ton + 1.1 * (Nuage - 0.5) + 0.5 * (Tache - 0.5)));
	Be.C *= lerp(0.80, 1.18, saturate(G * 2.6)) * lerp(1.0, 0.80, Vieux);
	// Les roues ont noirci deux bandes. La terre des bas-cotes gagne sur les bords.
	Be.C *= 1.0 - 0.17 * smoothstep(0.36, 0.10, abs(abs(Travers) - 0.72));
	Be.C = lerp(Be.C, float3(0.120, 0.096, 0.068) * Te.Piste(P) * lerp(0.8, 1.2, G * 3.0), saturate(0.75 * smoothstep(1.15, 1.95, abs(Travers) + 1.1 * (Nuage - 0.5)) + 0.55 * Vieux * smoothstep(0.52, 0.72, Tache * 0.5 + Nuage * 0.5)));
	float3 Fele = L.Cases((PF + (float2(B.Value(PF / 0.4), B.Value(PF / 0.4 + 31.0)) - 0.5) * 0.35) / 1.25);
	float Fente = lerp(0.55, 1.0, B.Value(PF / 0.5 + 70.0)) * smoothstep(0.018, 0.003, Fele.y - Fele.x) * step(0.97 - 0.62 * Vieux, L.Hasard(floor(PF / 2.6) + 5.0));
	float Joint = smoothstep(0.020 + 0.5 * Vu, 0.006, Bord);
	Be.C = lerp(Be.C, float3(0.045, 0.062, 0.022), 0.75 * Vieux * smoothstep(0.075, 0.015, Bord + 0.05 * (Tache - 0.5)) * step(0.35, L.Hasard(float2(Num, 8.1))) * Net);
	Be.C *= 1.0 - 0.75 * Net * max(Joint, 0.85 * Fente);
	Be.H = 0.45 + 0.3 * G; Be.N *= 0.30; Be.R = 0.84; Be.O = lerp(1.0, 0.7, Net * max(Joint, Fente));
	F = K.Fondre(F, Be, Beton);
}
float Remue = saturate(abs(Creux) / 0.022);
F.C = lerp(F.C, lerp(float3(0.095, 0.066, 0.042), float3(0.062, 0.042, 0.026), Petit) * lerp(0.7, 1.3, F.H), Remue * 0.92);
float Trempe = smoothstep(0.35, 0.95, Mouille);
F.C *= lerp(1.0, 0.46, Trempe) * lerp(0.55, 1.0, F.O);
Rugueux = lerp(F.R, 0.38, Trempe * 0.8);
float Fort = lerp(1.0, 0.75, Recul) * (1.0 - Cimes);
float2 Foret2 = float2(0, 0);
if (Cimes > 0.0 && Cote > 0.0) { float3 CX = L.Cases((P + float2(1.2, 0)) / 7.0), CY = L.Cases((P + float2(0, 1.2)) / 7.0); Foret2 = float2(CX.x - Cime.x, CY.x - Cime.x) * 4.5 * Cote * Cimes; }
Pente = normalize(float3(Base.xy + F.N * Base.z * Fort + Foret2, Base.z) + Pousse * 1.1);
Luisant = 0.3;
if (Eaux > -0.05)
{
	// L'eau passe entre les cailloux : ils percent au bord, puis disparaissent. Trouble et brune des quelques centimetres.
	// Sur la terre de foret, rien ne perce : son grain trop fin ferait scintiller le bord.
	float Dessus = Eaux - (F.H - 0.30) * 0.030 * (1.0 - Terreau) * saturate(1.5 - Loin / 24.0), Bassin = smoothstep(0.0, lerp(0.007, 0.012, Terreau), Dessus);
	float Trouble = 1.0 - exp(-max(Dessus, 0.0) * 42.0);
	float3 Fond = lerp(float3(0.054, 0.044, 0.031), float3(0.028, 0.021, 0.014), Terreau) * lerp(0.85, 1.15, Petit);
	F.C = lerp(F.C, lerp(F.C * 0.75, Fond, Trouble), Bassin);
	// La rive est mouillee mais mate : la surface ne brille qu'une fois lisse.
	Rugueux = lerp(max(Rugueux, lerp(0.5, 0.7, Terreau)), 0.035, Bassin * Bassin);
	Luisant = lerp(Luisant, 0.5, Bassin);
	float2 Ride = (float2(B.Value(PF / 0.31 + Temps * 0.35), B.Value(PF / 0.31 + 40.0 - Temps * 0.30)) - 0.5) * 0.012;
	if (Pluie > 0.02 && Loin < 30.0) { Ride += (O.Ronds(PF / 0.20, Temps * 1.4) + O.Ronds(PF / 0.27 + 7.3, Temps * 1.1 + 0.4)) * 0.26 * saturate(Pluie * 1.5) * saturate(1.5 - Loin / 20.0); }
	Pente = normalize(lerp(Pente, float3(Ride, 1.0), Bassin));
}
""" + AU_LOIN + """
F.C = lerp(F.C, Filet, Cours);
Rugueux = lerp(Rugueux, 0.42, Cours);
return F.C;
"""


def outputs(made, names):
    more = []
    for name, kind in names:
        one = unreal.CustomOutput()
        one.set_editor_property("output_name", name)
        one.set_editor_property("output_type", kind)
        more.append(one)
    made.set_editor_property("additional_outputs", more)


def custom_many(mat, code, sources, more, y=0):
    # Un seul calcul pour la couleur, la pente et la rugosite.
    pins = []
    for name in sources:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    made = node(mat, unreal.MaterialExpressionCustom, -300, y, code=carte(code), output_type=FLOAT3, inputs=pins)
    outputs(made, more)
    for name, (source, pin) in sources.items():
        link(source, pin, made, name)
    return made


def output(a, pin, prop):
    if not LIB.connect_material_property(a, pin, prop):
        raise RuntimeError("sortie impossible " + pin)


def table(mat, name, y, texture, kind):
    made = node(mat, unreal.MaterialExpressionTextureObjectParameter, -900, y, parameter_name=name)
    made.set_editor_property("texture", texture)
    made.set_editor_property("sampler_type", kind)
    return made


def constant(mat, value, y):
    return node(mat, unreal.MaterialExpressionConstant, -900, y, r=value)


def short(mat, source, y):
    made = node(mat, unreal.MaterialExpressionTruncateLWC, -1000, y)
    link(source, "", made, "")
    return made


def ground(name, code, real, near):
    mat = new_material(name)
    mat.set_editor_property("tangent_space_normal", False)
    fine, color, time = common(mat)
    LINEAR = unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
    zero = node(mat, unreal.MaterialExpressionConstant2Vector, -1200, 900)
    flat = plain_picture()
    sources = {
        "WP": (fine, ""), "AP": (short(mat, node(mat, unreal.MaterialExpressionWorldPosition, -1200, 60), 60), ""),
        "Oeil": (short(mat, node(mat, unreal.MaterialExpressionCameraPositionWS, -1200, 120), 120), ""),
        "VN": (node(mat, unreal.MaterialExpressionVertexNormalWS, -1200, 180), ""), "VA": (color, "A"), "VR": (color, "R"),
        "Voie": (node(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 240, coordinate_index=3) if near else zero, ""),
        "Dalle": (node(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 270, coordinate_index=1) if near else node(mat, unreal.MaterialExpressionConstant2Vector, -1000, 270, r=2.5, g=0.0), ""),
        "Etat": (node(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 300, coordinate_index=2) if near else zero, ""),
        "Pres": (constant(mat, 1.0 if near else 0.0, 360), ""), "Lisse": (constant(mat, 0.0 if near or real else 1.3, 420), ""),
        "Eau": (scalar(mat, "Eau", 0.0, 480), ""), "Flaques": (scalar(mat, "Flaques", 0.0, 500), ""), "Pluie": (scalar(mat, "Pluie", 0.0, 520), ""), "Temps": (time, ""),
        "Etang": (node(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 540, coordinate_index=0) if near else zero, ""),
    }
    for i, texture in enumerate(("Sols", "Pistes", "PourtourSols", "Normales", "PourtourNormales", "Torrents")):
        sources[texture] = (table(mat, texture, 560 + 60 * i, flat, LINEAR), "")
    if real:
        # L'astre qui eclaire : le soleil, ou la lune une fois qu'il est couche.
        sources["Soleil"] = (custom(mat, "return Jour.z > -0.05 || dot(Lune, Lune) < 0.5 ? Jour : Lune;", FLOAT3, {
            "Jour": (node(mat, unreal.MaterialExpressionSkyAtmosphereLightDirection, -1200, 1020), ""),
            "Lune": (node(mat, unreal.MaterialExpressionSkyAtmosphereLightDirection, -1200, 1080, light_index=1), "")}, 1020), "")
        sources["Couleurs"] = (table(mat, "Couleurs", 900, unreal.load_asset("/Game/Decor/T_Couleurs"), unreal.MaterialSamplerType.SAMPLERTYPE_COLOR), "")
        sources["Reliefs"] = (table(mat, "Reliefs", 960, unreal.load_asset("/Game/Decor/T_Reliefs"), LINEAR), "")
    made = custom_many(mat, code, sources, [("Pente", FLOAT3), ("Rugueux", FLOAT1), ("Luisant", FLOAT1)])
    output(made, "return", unreal.MaterialProperty.MP_BASE_COLOR)
    output(made, "Pente", unreal.MaterialProperty.MP_NORMAL)
    output(made, "Rugueux", unreal.MaterialProperty.MP_ROUGHNESS)
    output(made, "Luisant", unreal.MaterialProperty.MP_SPECULAR)
    if near:
        # La surface d'une flaque est plate : le sol dessine monte jusqu'au niveau de l'eau.
        out(custom(mat, "float P = 1.0 - Flaques; return float3(0, 0, max(0.0, Etang.x - P * (Etang.y + 0.03 * P)) * 100.0);", FLOAT3, {"Flaques": (scalar(mat, "Flaques", 0.0, 1100), ""), "Etang": (node(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 1160, coordinate_index=0), "")}, 1100), unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    finish(mat, name)


# --- Objets : chalet, jeep, garage ---------------------------------------------------------------------------------
# Matiere : 0 peinture, 1 bois, 2 pierre, 3 ardoise, 4 metal, 5 caoutchouc, 6 verre, 7 tissu. LP : place dans l'objet, en m.
OBJET = NOISE + """
struct FLieu
{
	float Hasard(float2 P) { P = frac(P * float2(0.1031, 0.1130)); P += dot(P, P.yx + 33.33); return frac((P.x + P.y) * P.x * 7.13); }
	float3 Cases(float2 P)
	{
		float2 I = floor(P), F = frac(P); float A = 9, C = 9, N = 0;
		for (int X = -1; X <= 1; ++X) { for (int Y = -1; Y <= 1; ++Y) { float2 D = float2(X, Y); float2 R = D + 0.12 + 0.76 * float2(Hasard(I + D), Hasard(I + D + 57.3)) - F; float L = length(R); if (L < A) { C = A; A = L; N = Hasard(I + D + 11.9); } else if (L < C) { C = L; } } }
		return float3(A, C, N);
	}
};
FLieu L;
float3 M = LP / 100.0 * Taille.xyz / 100.0;
float3 AN = abs(LN * Taille.xyz);
AN = abs(LN);
float2 UV = AN.x > max(AN.y, AN.z) ? float2(M.y, M.z) : AN.y > AN.z ? float2(M.x, M.z) : float2(M.x, M.y);
if (AN.z >= max(AN.x, AN.y) && Taille.y > Taille.x) { UV = UV.yx; }
UV += Taille.xy * 0.0137;
"""
OBJET_CARTOON = OBJET + """
float3 T = Color.rgb;
float Brosse = B.Fbm(UV * float2(3.0, 9.0) + 7.0);
if (Matiere > 0.5 && Matiere < 1.5)
{
	float Rang = UV.y / 0.21, I = floor(Rang), F = frac(Rang);
	T *= lerp(0.72, 1.40, L.Hasard(float2(I, 3.0)));
	T *= lerp(0.82, 1.18, smoothstep(0.40, 0.60, B.Fbm(float2(UV.x * 1.1, I * 7.0 + F * 3.0))));
	T *= lerp(0.38, 1.0, smoothstep(0.0, 0.10, F) * smoothstep(1.0, 0.92, F));
}
else if (Matiere > 1.5 && Matiere < 2.5)
{
	float3 V = L.Cases(UV * float2(2.1, 3.0));
	T = lerp(T * float3(0.75, 0.78, 0.95), T * float3(1.5, 1.42, 1.32), V.z);
	T = lerp(T * 0.25 + 0.03, T, smoothstep(0.05, 0.16, V.y - V.x));
}
else if (Matiere > 2.5 && Matiere < 3.5)
{
	float Rang = UV.y / 0.34, I = floor(Rang), F = frac(Rang), Colonne = UV.x / 0.42 + 0.5 * fmod(abs(I), 2.0), G = frac(Colonne);
	T *= lerp(0.70, 1.55, L.Hasard(float2(floor(Colonne), I)));
	T *= lerp(0.40, 1.0, smoothstep(0.0, 0.12, F) * smoothstep(0.0, 0.07, G) * smoothstep(1.0, 0.93, G));
}
else { T = (Matiere < 0.5 ? T * 1.7 + 0.018 : T * 1.25 + float3(0.016, 0.016, 0.022)) * lerp(0.92, 1.08, smoothstep(0.42, 0.58, Brosse)); }
Rugueux = Matiere > 5.5 && Matiere < 6.5 ? 0.12 : Matiere > 3.5 && Matiere < 4.5 ? 0.45 : Matiere < 0.5 ? 0.55 : 0.9;
Brillant = 0.0;
return T;
"""
OBJET_REEL = OBJET + """
float3 T = Color.rgb;
float Sale = B.Fbm(UV * 2.3 + 11.0), Grain = B.Fbm(UV * 21.0);
Rugueux = 0.42; Brillant = 0.0;
float Num = Matiere < 0.5 ? -1.0 : Matiere < 1.5 ? 11.0 : Matiere < 2.5 ? 10.0 : Matiere < 3.5 ? 12.0 : -1.0;
if (Num > 0.0)
{
	float Pas = Num == 11.0 ? 2.2 : Num == 10.0 ? 2.0 : 2.6;
	float2 Q = float2(UV.x, -UV.y) / Pas;
	float4 A = Couleurs.Sample(CouleursSampler, float3(Q, Num)), D = Reliefs.Sample(CouleursSampler, float3(Q, Num));
	float G = dot(A.rgb, float3(0.3, 0.6, 0.1));
	if (Num == 11.0) { float V = dot(T, float3(0.3, 0.6, 0.1)); T = lerp(G * float3(1.12, 1.0, 0.86), A.rgb, 0.30) * lerp(V * float3(1.25, 0.98, 0.72), T, 0.45) * 4.6 + 0.004; }
	else if (Num == 10.0) { T = lerp(G.xxx * float3(1.02, 1.0, 0.96), A.rgb, 0.25) * 1.5; }
	else { T = lerp(G.xxx, A.rgb, 0.5) * float3(0.55, 0.56, 0.60); }
	T *= D.a * lerp(0.75, 1.1, Sale); Rugueux = D.b;
}
else if (Matiere > 3.5 && Matiere < 4.5) { Brillant = 0.85; Rugueux = lerp(0.35, 0.6, Sale); T *= lerp(0.8, 1.1, Grain); }
else if (Matiere > 4.5 && Matiere < 5.5) { Rugueux = 0.9; T = lerp(T, float3(0.09, 0.07, 0.05), 0.5 * Sale); }
else if (Matiere > 5.5 && Matiere < 6.5) { Rugueux = 0.05; }
else
{
	// Une peinture qui a vecu : poussiere vers le bas, brillance inegale.
	float Bas = saturate(0.5 - M.z / max(Taille.z / 100.0, 0.2));
	T = lerp(T, float3(0.16, 0.13, 0.095), saturate(Sale * 1.4 - 0.55 + 0.35 * Bas));
	Rugueux = lerp(0.34, 0.75, saturate(Sale * 1.3 - 0.3));
}
return T;
"""


def thing(name, code, real):
    mat = new_material(name)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    place = node(mat, unreal.MaterialExpressionTransformPosition, -900, 0, transform_source_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD,
                 transform_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    link(node(mat, unreal.MaterialExpressionWorldPosition, -1200, 0), "", place, "")
    turn = node(mat, unreal.MaterialExpressionTransform, -900, 120, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    link(node(mat, unreal.MaterialExpressionVertexNormalWS, -1200, 120), "", turn, "")
    sources = {
        "LP": (short(mat, place, 0), ""), "LN": (turn, ""),
        "Color": (node(mat, unreal.MaterialExpressionVectorParameter, -900, 240, parameter_name="Color", default_value=unreal.LinearColor(0.5, 0.5, 0.5, 1)), ""),
        "Taille": (node(mat, unreal.MaterialExpressionVectorParameter, -900, 400, parameter_name="Taille", default_value=unreal.LinearColor(100, 100, 100, 1)), ""),
        "Matiere": (scalar(mat, "Matiere", 0.0, 560), ""),
    }
    if real:
        sources["Couleurs"] = (table(mat, "Couleurs", 640, unreal.load_asset("/Game/Decor/T_Couleurs"), unreal.MaterialSamplerType.SAMPLERTYPE_COLOR), "")
        sources["Reliefs"] = (table(mat, "Reliefs", 720, unreal.load_asset("/Game/Decor/T_Reliefs"), unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR), "")
    made = custom_many(mat, code, sources, [("Rugueux", FLOAT1), ("Brillant", FLOAT1)])
    output(made, "return", unreal.MaterialProperty.MP_BASE_COLOR)
    output(made, "Rugueux", unreal.MaterialProperty.MP_ROUGHNESS)
    output(made, "Brillant", unreal.MaterialProperty.MP_METALLIC)
    # Un phare, un feu, une fenetre allumee : zero pour tout le reste.
    out(custom(mat, "return Color.rgb * Lueur;", FLOAT3, {"Color": sources["Color"], "Lueur": (scalar(mat, "Lueur", 0.0, 1000), "")}, 900), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    finish(mat, name)


# --- La jeep ---------------------------------------------------------------------------------------------------------
# Genre : 0 peinture, 1 plastique, 2 metal, 3 caoutchouc, 4 tissu, 5 verre de feu, 6 chrome. La teinte (Color), le fini (Mat : 0 brillant, 1 mat)
# et l'usure (Usure : 0 neuve) sont des parametres : rayures et rouille se posent par-dessus n'importe quelle couleur.
# VC.r vaut 1 sur les aretes. Place : la charniere de la piece, pour savoir ou elle est dans la jeep.
VOITURE = NOISE + """
float3 M = LP / 100.0, JP = M + Place.xyz / 100.0, AN = abs(LN);
float2 UV = AN.x > max(AN.y, AN.z) ? M.yz : AN.y > AN.z ? M.xz : M.xy;
UV += Place.xy * 0.0137 + (AN.x > max(AN.y, AN.z) ? 3.1 : AN.y > AN.z ? 7.7 + sign(LN.y) : 0.0);
float Tache = B.Fbm(UV * 2.3 + 11.0), Grain = B.Fbm(UV * 21.0);
float Bas = saturate((0.12 - JP.z) * 2.4);
float Poussiere = saturate(Tache * 1.6 - 0.74 + 0.62 * Bas) * Sale;
float3 T = Color.rgb;
Rugueux = 0.5; Brillant = 0.0; Vernis = 0.0;
float Fin = saturate(1.5 - Loin / 700.0);
float Rayure = 0.0, Rouille = 0.0;
if (Genre < 0.5)
{
	float N = B.Fbm(UV * 3.3 + 3.0) * 0.6 + B.Fbm(UV * 17.0 + 5.0) * 0.4;
	Rouille = smoothstep(0.690, 0.750, N + 0.095 * VC.r + 0.055 * Bas + 0.25 * (Usure - 0.45)) * step(0.01, Usure);
	for (int K = 0; K < 3; ++K)
	{
		float A = 0.25 + K * 0.95 + 0.3 * sin(UV.x * 0.9 + K), C = cos(A), S = sin(A);
		float2 R = float2(UV.x * C + UV.y * S, UV.y * C - UV.x * S);
		Rayure = max(Rayure, smoothstep(0.90, 0.97, B.Value(float2(R.x * 1.9 + K * 31.0, R.y * 210.0))) * smoothstep(0.55, 0.70, B.Fbm(UV * 1.4 + K * 17.0)));
	}
	Rayure *= Fin * saturate(Usure * 1.7);
}
"""
VOITURE_REEL = VOITURE + """
float3 Terre = float3(0.165, 0.135, 0.098);
if (Genre < 0.5)
{
	T = lerp(T, T * 0.55 + 0.13, 0.75 * Rayure);
	T = lerp(T, lerp(float3(0.045, 0.016, 0.009), float3(0.120, 0.042, 0.017), Grain), Rouille);
	T = lerp(T, Terre, 0.75 * Poussiere);
	Rugueux = lerp(lerp(0.36, 0.66, Mat) + 0.10 * (Tache - 0.5), 0.92, max(Rouille, Poussiere));
	Vernis = (1.0 - Mat) * (1.0 - Rouille) * (1.0 - 0.85 * Poussiere) * (1.0 - 0.6 * Rayure);
}
else if (Genre < 1.5) { Rugueux = lerp(0.58, 0.72, Grain); T = lerp(T * lerp(0.85, 1.15, Grain), Terre, 0.45 * Poussiere); }
else if (Genre < 2.5) { Brillant = 0.9 * (1.0 - Poussiere); Rugueux = lerp(0.30, 0.52, Tache) + 0.3 * Poussiere; T = lerp(T, Terre, 0.6 * Poussiere); }
else if (Genre < 3.5) { Rugueux = 0.88; T = lerp(T, Terre * 0.6, saturate(0.25 * Tache + 0.35 * Poussiere)); }
else if (Genre < 4.5) { float Fil = 0.5 + 0.5 * sin(UV.x * 1900.0) * sin(UV.y * 1900.0); Rugueux = 0.95; T *= lerp(0.92, lerp(0.72, 1.25, Fil), saturate(1.4 - Loin / 160.0)) * lerp(0.9, 1.1, Tache); }
else if (Genre < 5.5) { Rugueux = 0.12; Vernis = 1.0; T *= lerp(0.75, 1.1, smoothstep(0.3, 0.7, frac(UV.x * 90.0)) * saturate(1.5 - Loin / 500.0)); }
else { Brillant = 1.0; Rugueux = 0.10; }
return T;
"""
VOITURE_CARTOON = VOITURE + """
if (Genre < 0.5)
{
	T = T * 1.7 + 0.018;
	T = lerp(T, T * 0.6 + 0.16, 0.7 * Rayure);
	T = lerp(T, float3(0.30, 0.10, 0.035), Rouille);
	T = lerp(T, float3(0.26, 0.19, 0.12), smoothstep(0.35, 0.5, Poussiere) * 0.6);
}
else if (Genre < 5.5) { T = T * 1.25 + float3(0.016, 0.016, 0.022); }
Rugueux = Genre < 0.5 ? lerp(0.40, 0.75, Mat) : Genre > 5.5 ? 0.2 : Genre > 4.5 ? 0.15 : Genre > 1.5 && Genre < 2.5 ? 0.45 : 0.85;
Vernis = Genre < 0.5 ? 0.5 * (1.0 - Mat) * (1.0 - Rouille) : 0.0;
return T;
"""


def bodywork(name, code):
    mat = new_material(name)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_CLEAR_COAT)
    place = node(mat, unreal.MaterialExpressionTransformPosition, -900, 0, transform_source_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD,
                 transform_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    link(node(mat, unreal.MaterialExpressionWorldPosition, -1200, 0), "", place, "")
    turn = node(mat, unreal.MaterialExpressionTransform, -900, 120, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    link(node(mat, unreal.MaterialExpressionVertexNormalWS, -1200, 120), "", turn, "")
    color = node(mat, unreal.MaterialExpressionVectorParameter, -900, 240, parameter_name="Color", default_value=unreal.LinearColor(0.5, 0.5, 0.5, 1))
    sources = {
        "LP": (short(mat, place, 0), ""), "LN": (turn, ""), "VC": (node(mat, unreal.MaterialExpressionVertexColor, -1000, 180), ""), "Color": (color, ""),
        "Place": (node(mat, unreal.MaterialExpressionVectorParameter, -900, 400, parameter_name="Place", default_value=unreal.LinearColor(0, 0, 0, 0)), ""),
        "Genre": (scalar(mat, "Genre", 0.0, 560), ""), "Mat": (scalar(mat, "Mat", 0.0, 640), ""), "Usure": (scalar(mat, "Usure", 0.0, 720), ""),
        "Sale": (scalar(mat, "Sale", 0.55, 800), ""), "Loin": (node(mat, unreal.MaterialExpressionPixelDepth, -900, 880), ""),
    }
    made = custom_many(mat, code, sources, [("Rugueux", FLOAT1), ("Brillant", FLOAT1), ("Vernis", FLOAT1)])
    # Python ne connait pas les sorties du vernis : on passe par le paquet d'attributs.
    whole = node(mat, unreal.MaterialExpressionMakeMaterialAttributes, 0, 0)
    link(made, "return", whole, "BaseColor")
    link(made, "Rugueux", whole, "Roughness")
    link(made, "Brillant", whole, "Metallic")
    link(made, "Vernis", whole, "ClearCoat")
    link(node(mat, unreal.MaterialExpressionConstant, -300, 700, r=0.06), "", whole, "ClearCoatRoughness")
    link(custom(mat, "return Color.rgb * Lueur;", FLOAT3, {"Color": (color, ""), "Lueur": (scalar(mat, "Lueur", 0.0, 1000), "")}, 900), "", whole, "EmissiveColor")
    mat.set_editor_property("use_material_attributes", True)
    output(whole, "", unreal.MaterialProperty.MP_MATERIAL_ATTRIBUTES)
    finish(mat, name)


def pane(name):
    # Une vitre : presque invisible de face, elle prend le ciel quand on la regarde de biais.
    mat = new_material(name)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    out(node(mat, unreal.MaterialExpressionVectorParameter, -900, 0, parameter_name="Color", default_value=unreal.LinearColor(0.01, 0.014, 0.013, 1)), unreal.MaterialProperty.MP_BASE_COLOR)
    slant = node(mat, unreal.MaterialExpressionFresnel, -900, 200, exponent=5.0, base_reflect_fraction=0.0)
    out(custom(mat, "return saturate(Opacite + (1.0 - Opacite) * 0.55 * saturate(Biais));", FLOAT1, {"Opacite": (scalar(mat, "Opacite", 0.12, 300), ""), "Biais": (slant, "")}, 200), unreal.MaterialProperty.MP_OPACITY)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 400, r=0.04), unreal.MaterialProperty.MP_ROUGHNESS)
    finish(mat, name)


# --- Les pieces mecaniques ---------------------------------------------------------------------------------------------
# Une seule matiere pour toutes : chaque point porte le numero de la sienne (EInk dans OffroadPartShapes.cpp, meme ordre).
# Sorte : 0 acier nu, 1 peint ou anodise, 2 alliage qui ternit sans rouiller, 3 caoutchouc et plastique, 4 creux.
PIECE = NOISE + """
const float4 Teintes[20] = {
	float4(0.115, 0.108, 0.100, 0.62), float4(0.42, 0.42, 0.42, 0.34), float4(0.56, 0.57, 0.58, 0.42), float4(0.80, 0.80, 0.80, 0.12),
	float4(0.016, 0.016, 0.017, 0.62), float4(0.013, 0.013, 0.014, 0.88), float4(0.020, 0.020, 0.022, 0.36), float4(0.46, 0.014, 0.012, 0.32),
	float4(0.72, 0.36, 0.010, 0.34), float4(0.012, 0.085, 0.42, 0.28), float4(0.78, 0.47, 0.13, 0.26), float4(0.020, 0.021, 0.023, 0.22),
	float4(0.47, 0.42, 0.39, 0.30), float4(0.62, 0.26, 0.13, 0.36), float4(0.72, 0.13, 0.010, 0.36), float4(0.62, 0.62, 0.60, 0.34),
	float4(0.004, 0.004, 0.004, 0.95), float4(0.19, 0.20, 0.21, 0.44), float4(0.020, 0.30, 0.035, 0.40), float4(0.30, 0.018, 0.014, 0.92) };
const float Sortes[20] = { 0, 0, 2, 0, 3, 3, 1, 1, 1, 1, 2, 3, 2, 2, 1, 1, 4, 1, 3, 3 };
const float Metaux[20] = { 0.75, 1, 1, 1, 0, 0, 0, 0, 0, 0.55, 1, 0, 1, 1, 0, 0, 0, 0.3, 0, 0 };
int Encre = clamp(int(floor(TC.x + 0.5)), 0, 19);
float3 P = LP / 100.0, AN = abs(LN);
float2 UV = AN.x > max(AN.y, AN.z) ? P.yz : AN.y > AN.z ? P.xz + 7.7 : P.xy + 3.1;
float Fin = saturate(1.5 - Loin / 500.0);
float Large = B.Fbm(UV * 9.0 + 11.0), Moyen = B.Fbm(UV * 34.0 + 5.0), Grain = B.Fbm(UV * 150.0);
float3 T = Teintes[Encre].rgb;
float Sorte = Sortes[Encre];
Rugueux = Teintes[Encre].a; Brillant = Metaux[Encre];
float N = Large * 0.55 + Moyen * 0.45 + 0.07 * VC.r;
float Rouille = 0.0, Terni = 0.0;
if (Sorte < 0.5) { Rouille = smoothstep(0.78, 0.92, N + 0.66 * Usure) * step(0.02, Usure); }
else if (Sorte < 1.5) { Rouille = smoothstep(0.70, 0.76, N + 0.33 * Usure) * step(0.02, Usure); }
else if (Sorte < 2.5) { Terni = saturate(Usure * 1.3) * smoothstep(0.35, 0.65, N); }
// La fonte brute a du grain ; le carbone, ses fils croises.
if (Encre == 0) { T *= lerp(1.0, lerp(0.75, 1.25, Grain), Fin); }
if (Encre == 11) { float2 F = floor(UV * 260.0); T *= lerp(1.0, fmod(abs(F.x + F.y), 2.0) < 0.5 ? 0.55 : 1.9, saturate(1.3 - Loin / 220.0)); }
if (Encre == 12) { T = lerp(T, float3(0.16, 0.20, 0.46), 0.55 * smoothstep(0.48, 0.66, Large)); }
float3 Brun = lerp(lerp(float3(0.060, 0.020, 0.010), float3(0.21, 0.072, 0.022), Moyen), float3(0.30, 0.125, 0.045), smoothstep(0.55, 0.75, Grain) * 0.7);
float Crasse = Sorte > 3.5 ? 0.0 : saturate(B.Fbm(UV * 5.0 + 23.0) * 1.7 - 0.95 + 0.55 * Sale) * Sale;
"""
PIECE_REEL = PIECE + """
T = lerp(T, T * 0.42 + 0.035, Terni);
T = lerp(T, Brun, Rouille);
T = lerp(T, Sorte > 2.5 ? float3(0.110, 0.092, 0.068) : float3(0.040, 0.032, 0.024), 0.75 * Crasse);
Rugueux = lerp(lerp(Rugueux + 0.10 * (Moyen - 0.5), 0.72, Terni), 0.94, max(Rouille, Crasse));
Brillant *= (1.0 - Rouille) * (1.0 - 0.55 * Terni) * (1.0 - 0.9 * Crasse);
return T;
"""
PIECE_CARTOON = PIECE + """
T = T * 1.35 + 0.02;
T = lerp(T, T * 0.55 + 0.05, Terni);
T = lerp(T, float3(0.33, 0.12, 0.04), smoothstep(0.35, 0.6, Rouille));
T = lerp(T, float3(0.10, 0.08, 0.06), 0.5 * smoothstep(0.3, 0.5, Crasse));
Rugueux = lerp(max(Rugueux, 0.35), 0.9, max(Rouille, Crasse));
Brillant *= 0.35 * (1.0 - Rouille);
return T;
"""


def machine(name, code):
    mat = new_material(name)
    place = node(mat, unreal.MaterialExpressionTransformPosition, -900, 0, transform_source_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD,
                 transform_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    link(node(mat, unreal.MaterialExpressionWorldPosition, -1200, 0), "", place, "")
    turn = node(mat, unreal.MaterialExpressionTransform, -900, 120, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    link(node(mat, unreal.MaterialExpressionVertexNormalWS, -1200, 120), "", turn, "")
    sources = {
        "LP": (short(mat, place, 0), ""), "LN": (turn, ""), "VC": (node(mat, unreal.MaterialExpressionVertexColor, -1000, 180), ""),
        "TC": (node(mat, unreal.MaterialExpressionTextureCoordinate, -900, 300), ""), "Usure": (scalar(mat, "Usure", 0.0, 400), ""),
        "Sale": (scalar(mat, "Sale", 0.1, 480), ""), "Loin": (node(mat, unreal.MaterialExpressionPixelDepth, -900, 560), ""),
    }
    made = custom_many(mat, code, sources, [("Rugueux", FLOAT1), ("Brillant", FLOAT1)])
    output(made, "return", unreal.MaterialProperty.MP_BASE_COLOR)
    output(made, "Rugueux", unreal.MaterialProperty.MP_ROUGHNESS)
    output(made, "Brillant", unreal.MaterialProperty.MP_METALLIC)
    finish(mat, name)


# Chaque arbre a son vert, et chaque coin de foret aussi : bleute, franc, ou tirant sur le jaune.
VERTS = """
float Vert = saturate(0.5 + 1.5 * (B.Fbm(P / 46.0 + 13.0) - 0.5) + 0.9 * (frac(Hasard * 7.31) - 0.5));
float3 Feuille = lerp(lerp(float3(0.80, 0.93, 1.04), float3(1, 1, 1), saturate(Vert * 2.0)), float3(1.26, 1.10, 0.66), saturate(Vert * 2.0 - 1.0));
"""

# --- Plantes et pierres, cartoon -------------------------------------------------------------------------------------
def toon_tree():
    mat = new_material("M_ArbreCartoon")
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    sources = {"VC": (node(mat, unreal.MaterialExpressionVertexColor, -1000, 0), ""), "Hasard": (node(mat, unreal.MaterialExpressionPerInstanceRandom, -1000, 150), ""),
               "AP": (short(mat, node(mat, unreal.MaterialExpressionWorldPosition, -1200, 300), 300), "")}
    # VC : clarte du bout des branches, hauteur, tronc.
    out(custom(mat, """
float Haut = AP.z / 100.0 + @GarageAltM;
float3 Fonce = lerp(float3(0.010, 0.060, 0.062), float3(0.022, 0.100, 0.050), Hasard);
float3 Clair = lerp(float3(0.060, 0.215, 0.105), float3(0.175, 0.330, 0.075), Hasard);
// Quelques melezes dores vers la limite des arbres.
float Dore = step(0.91, frac(Hasard * 7.31)) * smoothstep(1600.0, 1950.0, Haut);
Fonce = lerp(Fonce, float3(0.170, 0.105, 0.020), Dore); Clair = lerp(Clair, float3(0.600, 0.400, 0.085), Dore);
float T = saturate(VC.r * 0.85 + VC.g * 0.25);
float3 C = lerp(Fonce, Clair, smoothstep(0.15, 0.95, T));
return lerp(C, float3(0.120, 0.060, 0.035), VC.b);
""", FLOAT3, sources, 0), unreal.MaterialProperty.MP_BASE_COLOR)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 300, r=0.95), unreal.MaterialProperty.MP_ROUGHNESS)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 400, r=0.05), unreal.MaterialProperty.MP_SPECULAR)
    finish(mat, "M_ArbreCartoon")


def portraits():
    # Les images prises par la partie « portraits » (Tools/make-sapins.sh), dans Decor/Source/sapins.
    folder = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Decor", "Source", "sapins")
    for name, file, color in (("T_SapinsLoin", "couleur.png", True), ("T_SapinsLoinPente", "pente.png", False)):
        path = os.path.join(folder, file)
        if not os.path.exists(path):
            raise RuntimeError("portraits absents : lancer Tools/make-sapins.sh")
        task = unreal.AssetImportTask()
        for key, value in (("filename", path), ("destination_path", "/Game/Decor"), ("destination_name", name), ("automated", True), ("replace_existing", True), ("save", False)):
            task.set_editor_property(key, value)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        made = unreal.load_asset("/Game/Decor/" + name)
        made.set_editor_property("srgb", color)
        made.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
        unreal.EditorAssetLibrary.save_loaded_asset(made)


def fade(mat, y):
    # Ce que chaque sapin dit de lui (OffroadForest) : sa teinte, la distance ou il passe du scan au portrait, son pied en metres.
    # Sans ces nombres, un scan reste entier.
    return {name: (node(mat, unreal.MaterialExpressionPerInstanceCustomData, -1400, y + 80 * i, data_index=i, const_default_value=value), "")
            for i, (name, value) in enumerate((("Hasard", 0.5), ("Bascule", 1.0e7), ("PiedX", 0.0), ("PiedY", 0.0), ("PiedZ", 0.0)))}


# Le scan s'efface point par point pendant que le portrait apparait aux points laisses libres : ni saut, ni trou, ni double.
FONDU = """
float Loin = length(float3(PiedX, PiedY, PiedZ) - Oeil / 100.0);
float Part = saturate((Loin - Bascule) / @FadeM + 0.5);
float Grain = InterleavedGradientNoise(Parameters.SvPosition.xy, View.StateFrameIndexMod8);
"""


def far_tree():
    mat = new_material("M_ArbreReel")
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("tangent_space_normal", False)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("dither_opacity_mask", True)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    def sample(y, name, kind):
        made = node(mat, unreal.MaterialExpressionTextureSample, -1100, y)
        made.set_editor_property("texture", unreal.load_asset("/Game/Decor/" + name))
        made.set_editor_property("sampler_type", kind)
        return made
    color = sample(0, "T_SapinsLoin", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    slope = sample(300, "T_SapinsLoinPente", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    where = (short(mat, node(mat, unreal.MaterialExpressionWorldPosition, -1200, 600), 600), "")
    eye = (short(mat, node(mat, unreal.MaterialExpressionCameraPositionWS, -1200, 700), 700), "")
    plane = (node(mat, unreal.MaterialExpressionVertexNormalWS, -1200, 800), "")
    own = fade(mat, 1000)
    # Les memes teintes que les sapins de pres.
    made = custom(mat, NOISE + """
float2 P = AP.xy / 100.0;
float3 Ton = C * lerp(float3(0.76, 0.81, 0.77), float3(1.08, 1.04, 0.94), Hasard);
""" + VERTS + """
return Ton * Feuille * float3(0.72, 0.77, 0.78);
""", FLOAT3, {"C": (color, "RGB"), "Hasard": own["Hasard"], "AP": where}, 0)
    out(made, unreal.MaterialProperty.MP_BASE_COLOR)
    out(custom(mat, "return C * float3(0.24, 0.31, 0.13);", FLOAT3, {"C": (made, "")}, 200), unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    # Un plan vu par la tranche s'efface : les deux autres prennent le relais.
    # Au bout du monde dessine, chaque sapin s'efface aussi a sa propre distance : la foret peinte sur le relief prend la suite.
    out(custom(mat, FONDU + """
float3 V = Oeil - AP; V.z = 0;
float Reste = A * smoothstep(0.30, 0.78, abs(dot(Plan, normalize(V + 1e-3))));
if (GetShadowReplaceState()) { return Reste; }
float Fin = saturate((lerp(1010.0, 1185.0, frac(Hasard * 7.13)) - Loin) / 60.0 + 0.5);
return Part > Grain && Fin > Grain ? Reste : 0.0;
""", FLOAT1, dict(own, **{"A": (color, "A"), "AP": where, "Oeil": eye, "Plan": plane}), 400), unreal.MaterialProperty.MP_OPACITY_MASK)
    turn = node(mat, unreal.MaterialExpressionTransform, -600, 500, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    link(custom(mat, "return S * 2.0 - 1.0;", FLOAT3, {"S": (slope, "RGB")}, 500), "", turn, "")
    # Le portrait est pris d'un cote. Vu de l'autre, ses pentes se retournent. Un peu relevees : des aiguilles ne brillent pas comme un mur au soleil.
    out(custom(mat, "float3 W = normalize(N); if (dot(Plan, Oeil - AP) > 0) { W -= 2.0 * dot(W, Plan) * Plan; } return normalize(W + float3(0, 0, 0.45));", FLOAT3, {"N": (turn, ""), "AP": where, "Oeil": eye, "Plan": plane}, 600), unreal.MaterialProperty.MP_NORMAL)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 300, r=0.85), unreal.MaterialProperty.MP_ROUGHNESS)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 400, r=0.25), unreal.MaterialProperty.MP_SPECULAR)
    finish(mat, "M_ArbreReel")


def toon_grass():
    mat = new_material("M_HerbeCartoon")
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("tangent_space_normal", False)
    mat.set_editor_property("two_sided", True)
    fine, color, time = common(mat)
    sources = {"AP": (short(mat, node(mat, unreal.MaterialExpressionWorldPosition, -1200, 60), 60), ""), "VC": (color, ""), "Hasard": (node(mat, unreal.MaterialExpressionPerInstanceRandom, -1000, 150), "")}
    # Le pied a exactement la couleur du sol : la touffe en sort. VC.b : petale.
    out(custom(mat, NOISE + "float2 P = AP.xy / 100.0; float Haut = AP.z / 100.0 + @GarageAltM, Vu = 0.02;" + HERBE_CARTOON + """
float3 C = lerp(Herbe * 0.86, Herbe * float3(1.30, 1.26, 1.10) + float3(0.012, 0.016, 0.004), VC.r * VC.r);
float3 Fleur = Hasard < 0.34 ? float3(0.93, 0.90, 0.84) : Hasard < 0.62 ? float3(0.95, 0.60, 0.03) : Hasard < 0.84 ? float3(0.36, 0.16, 0.66) : float3(0.86, 0.14, 0.26);
return lerp(C, lerp(Fleur, float3(0.90, 0.50, 0.03), VC.g), VC.b);
""", FLOAT3, sources, 0), unreal.MaterialProperty.MP_BASE_COLOR)
    out(meadow_normal(mat, 200), unreal.MaterialProperty.MP_NORMAL)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 300, r=0.95), unreal.MaterialProperty.MP_ROUGHNESS)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 400, r=0.03), unreal.MaterialProperty.MP_SPECULAR)
    sway(mat, sources, time, 45.0)
    finish(mat, "M_HerbeCartoon")


def sway(mat, sources, time, far):
    # Le vent, et l'herbe qui rentre dans le sol au loin au lieu de disparaitre d'un coup.
    more = {"AP": sources["AP"], "VC": sources["VC"], "Temps": (time, ""), "Oeil": (short(mat, node(mat, unreal.MaterialExpressionCameraPositionWS, -1200, 520), 520), "")}
    out(custom(mat, """
float Loin = length(AP - Oeil) / 100.0;
float2 P = AP.xy / 100.0;
float Vague = sin(Temps * 1.7 + P.x * 0.55 + P.y * 0.31) + 0.5 * sin(Temps * 3.9 + P.x * 1.9 - P.y * 1.3);
return float3(float2(3.6, 2.0) * Vague * VC.r * VC.r, -55.0 * smoothstep(%.1f, %.1f, Loin));
""" % (far * 0.72, far), FLOAT3, more, 520), unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)


def toon_stone():
    mat = new_material("M_PierreCartoon")
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    sources = {"N": (node(mat, unreal.MaterialExpressionPixelNormalWS, -1000, 0), ""), "Hasard": (node(mat, unreal.MaterialExpressionPerInstanceRandom, -1000, 150), ""),
               "AP": (short(mat, node(mat, unreal.MaterialExpressionWorldPosition, -1200, 300), 300), "")}
    out(custom(mat, NOISE + """
float3 C = lerp(float3(0.330, 0.325, 0.385), float3(0.540, 0.505, 0.500), Hasard);
float T = B.Fbm(float2(AP.x + AP.y, AP.z * 2.2) / 38.0);
C *= lerp(0.84, 1.14, smoothstep(0.44, 0.56, T));
return lerp(C * float3(1.15, 1.15, 1.22), C * float3(1.32, 1.26, 1.16), smoothstep(0.35, 0.80, N.z));
""", FLOAT3, sources, 0), unreal.MaterialProperty.MP_BASE_COLOR)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 300, r=0.95), unreal.MaterialProperty.MP_ROUGHNESS)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 400, r=0.05), unreal.MaterialProperty.MP_SPECULAR)
    finish(mat, "M_PierreCartoon")


# --- Ciel et image, cartoon ---------------------------------------------------------------------------------------------
# Les etoiles et la lune, les memes dans les deux styles. D : ou l'on regarde. Rend la lumiere a ajouter, et ce que la lune cache.
CIEL_NUIT = """
struct FNuit
{
	float4 Hasard(float3 P)
	{
		float4 Q = frac(P.xyzx * float4(0.1031, 0.1030, 0.0973, 0.1099));
		Q += dot(Q, Q.wzxy + 33.33);
		return frac((Q.xxyz + Q.yzzw) * Q.zywx);
	}
	// Une couche d'etoiles sur les six faces d'un cube. Serre : cases par face. Large : la taille d'une etoile, en degres.
	float3 Couche(float3 E, float Serre, float Large, float Rares)
	{
		float3 A = abs(E);
		float2 U; float Face;
		if (A.z >= A.x && A.z >= A.y) { U = E.xy / A.z; Face = E.z > 0 ? 0 : 1; }
		else if (A.x >= A.y) { U = E.yz / A.x; Face = E.x > 0 ? 2 : 3; }
		else { U = E.xz / A.y; Face = E.y > 0 ? 4 : 5; }
		U = (U + 1.0) * Serre;
		float2 Case = floor(U);
		float4 H = Hasard(float3(Case, Face * 7.0 + Serre));
		float2 Ecart = (frac(U) - 0.2 - 0.6 * H.xy) / Serre * 57.3 * max(0.6, 1.0 / (1.0 + dot((U / Serre - 1.0), (U / Serre - 1.0)) * 0.5));
		float Eclat = pow(H.z, Rares) * exp(-dot(Ecart, Ecart) / (Large * Large));
		return Eclat * lerp(float3(1.0, 0.78, 0.55), float3(0.66, 0.80, 1.0), smoothstep(0.15, 0.75, H.w));
	}
	float3 Etoiles(float3 D, float Tour, FBruit B)
	{
		// Le ciel tourne autour de l'etoile polaire : au nord (X va vers le sud), a la hauteur de la latitude.
		float3 Axe = float3(-0.6921, 0.0, 0.7218);
		float C = cos(Tour), S = sin(Tour);
		float3 E = D * C + cross(D, Axe) * S + Axe * dot(Axe, D) * (1.0 - C);
		float3 Vu = Couche(E, 12.0, 0.070, 14.0) * 3.4 + Couche(E, 30.0, 0.050, 11.0) * 1.3 + Couche(E, 70.0, 0.042, 7.0) * 0.34;
		// La Voie lactee : un ruban incline, avec ses trous de poussiere.
		float3 Pole = normalize(float3(0.45, 0.62, 0.64));
		float Bande = dot(E, Pole), Long = atan2(dot(E, normalize(cross(Pole, float3(0, 0, 1)))), dot(E, normalize(cross(Pole, cross(Pole, float3(0, 0, 1))))));
		float Nuee = B.Fbm(float2(Long * 3.1 + 9.0, Bande * 7.0 + 3.0)), Trous = B.Fbm(float2(Long * 6.0 + 40.0, Bande * 19.0 + 11.0));
		float Lait = exp(-Bande * Bande * 26.0) * (0.35 + 1.1 * Nuee) * lerp(1.0, smoothstep(0.30, 0.62, Trous), exp(-Bande * Bande * 240.0));
		Vu *= 1.0 + 1.4 * Lait;
		return Vu + Lait * float3(0.021, 0.024, 0.034);
	}
	// Le disque de la lune : ses mers, ses crateres clairs, son bord. A : ce qu'il cache derriere lui.
	float4 Lune(float3 D, float3 Vers, FBruit B)
	{
		const float Rayon = 0.0112;   // deux fois plus grande qu'en vrai, comme au teleobjectif
		float3 Cote = normalize(cross(Vers, float3(0, 0, 1))), Haut = cross(Cote, Vers);
		float2 Q = float2(dot(D, Cote), dot(D, Haut)) / Rayon;
		float R = length(Q);
		if (dot(D, Vers) < 0.5 || R > 1.2) { return 0; }
		float Mers = smoothstep(0.42, 0.62, B.Fbm(Q * 1.35 + float2(5.3, 2.1))), Grain = B.Fbm(Q * 7.0 + 20.0);
		float Teinte = lerp(1.0, 0.46, Mers) * lerp(0.84, 1.12, Grain);
		float2 Tycho = Q - float2(-0.12, -0.62);
		Teinte += 0.30 * exp(-dot(Tycho, Tycho) * 30.0) + 0.07 * smoothstep(0.6, 0.9, B.Value(float2(atan2(Tycho.y, Tycho.x) * 5.0, 1.0))) * exp(-dot(Tycho, Tycho) * 2.0);
		// Presque pleine : l'ombre mord un bord.
		float3 N = float3(Q, sqrt(max(0.0, 1.0 - R * R)));
		Teinte *= smoothstep(-0.10, 0.45, dot(N, normalize(float3(0.62, 0.20, 0.76))));
		float Dedans = 1.0 - smoothstep(0.97, 1.03, R);
		return float4(Teinte * Dedans * float3(1.0, 0.95, 0.86), Dedans);
	}
	// L'heure bleue, juste apres le soleil : bleu profond en haut, rose a l'oppose, une bande orange la ou il vient de passer.
	float3 Crepuscule(float3 D, float3 Vers)
	{
		float Bas = asin(clamp(Vers.z, -1.0, 1.0)) * 57.3;
		float Force = smoothstep(2.0, -4.0, Bas) * smoothstep(-13.0, -5.5, Bas);
		float Face = 0.5 + 0.5 * dot(normalize(D.xy + 1e-4), normalize(Vers.xy + 1e-4)), Z = max(D.z, 0.0);
		float3 Bande = lerp(float3(0.052, 0.040, 0.082), float3(0.290, 0.112, 0.050), Face * Face * Face);
		float3 Milieu = lerp(float3(0.030, 0.038, 0.098), float3(0.105, 0.062, 0.095), Face * Face);
		float3 C = lerp(Bande, Milieu, smoothstep(0.0, 0.16, Z));
		return lerp(C, float3(0.016, 0.034, 0.100), smoothstep(0.10, 0.62, Z)) * Force;
	}
	float Halo(float3 D, float3 Vers) { float C = saturate(dot(D, Vers)); return 0.0035 * pow(C, 90.0) + 0.035 * pow(C, 2500.0); }
};
FNuit Ciel;
"""


def night_inputs(mat, y):
    direction = lambda name, at, value: (node(mat, unreal.MaterialExpressionVectorParameter, -1000, at, parameter_name=name, default_value=value), "")
    return {"Soleil": direction("Soleil", y, unreal.LinearColor(0.37, 0.8, 0.47, 0)), "Lune": direction("Lune", y + 160, unreal.LinearColor(-0.37, -0.8, 0.47, 0)),
            "Nuit": (scalar(mat, "Nuit", 0.0, y + 320), ""), "Tour": (scalar(mat, "Tour", 0.0, y + 400), ""), "Gris": (scalar(mat, "Gris", 0.0, y + 480), "")}


def real_sky():
    # Ne sert que la nuit. Le ciel lui-meme reste celui de l'atmosphere : ici, on y accroche la lune et les etoiles.
    mat = new_material("M_CielReel")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("is_sky", True)
    sources = {"AP": (short(mat, node(mat, unreal.MaterialExpressionWorldPosition, -1200, 0), 0), ""), "Oeil": (short(mat, node(mat, unreal.MaterialExpressionCameraPositionWS, -1200, 100), 100), ""),
               "Air": (node(mat, unreal.MaterialExpressionSkyAtmosphereViewLuminance, -1000, 100), ""), "Disque": (node(mat, unreal.MaterialExpressionSkyAtmosphereLightDiskLuminance, -1000, 160), "")}
    sources.update(night_inputs(mat, 240))
    out(custom(mat, NOISE + CIEL_NUIT + """
float3 D = normalize(AP - Oeil);
// Pres de l'horizon, l'air epais mange les etoiles. Les nuages de pluie cachent tout.
float Clair = smoothstep(0.55, 1.0, Nuit) * (1.0 - smoothstep(0.0, 0.7, Gris));
float Haut = smoothstep(-0.01, 0.30, D.z);
float4 L = Ciel.Lune(D, normalize(Lune.xyz), B);
float3 Vu = Ciel.Etoiles(D, Tour, B) * Haut * Haut * Clair * 0.55 * (1.0 - L.a);
Vu += (L.rgb * 1.15 * lerp(float3(1.0, 0.62, 0.34), float3(1, 1, 1), smoothstep(0.02, 0.30, D.z)) + Ciel.Halo(D, normalize(Lune.xyz)) * float3(0.70, 0.82, 1.0)) * smoothstep(0.15, 0.8, Nuit) * (1.0 - smoothstep(0.0, 0.8, Gris));
return Air + Disque + Vu + Ciel.Crepuscule(D, normalize(Soleil.xyz)) * (1.0 - 0.9 * Gris);
""", FLOAT3, sources, 0), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    finish(mat, "M_CielReel")


def toon_sky():
    mat = new_material("M_CielCartoon")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("is_sky", True)
    sources = {"AP": (short(mat, node(mat, unreal.MaterialExpressionWorldPosition, -1200, 0), 0), ""), "Oeil": (short(mat, node(mat, unreal.MaterialExpressionCameraPositionWS, -1200, 100), 100), ""),
               "Temps": (node(mat, unreal.MaterialExpressionTime, -1000, 100), ""), "Force": (scalar(mat, "Force", 1.5, 160), "")}
    sources.update(night_inputs(mat, 240))
    out(custom(mat, OBJET.split("float3 M =")[0] + CIEL_NUIT + """
float3 D = normalize(AP - Oeil);
float Z = D.z;
float3 C = lerp(float3(0.62, 0.84, 0.95), float3(0.19, 0.53, 0.88), smoothstep(-0.02, 0.26, Z));
C = lerp(C, float3(0.055, 0.265, 0.68), smoothstep(0.20, 0.85, Z));
// Le soir et le matin : l'horizon s'embrase du cote du soleil.
float Bas = 1.0 - smoothstep(0.02, 0.32, Soleil.z), Cote = 0.5 + 0.5 * dot(normalize(D.xy + 1e-4), normalize(Soleil.xy + 1e-4));
C = lerp(C, lerp(float3(0.62, 0.42, 0.60), float3(1.25, 0.52, 0.18), Cote * Cote), Bas * (1.0 - smoothstep(-0.05, 0.42 + 0.25 * Cote, Z)) * 0.85);
C = lerp(C, lerp(float3(0.045, 0.075, 0.17), float3(0.008, 0.016, 0.055), smoothstep(-0.05, 0.6, Z)), Nuit);
float4 PleineLune = Ciel.Lune(D, normalize(Lune.xyz), B);
float S =
 saturate(dot(D, normalize(Soleil.xyz)));
C += float3(1.0, 0.72, 0.36) * (0.16 * pow(S, 6.0) + 0.35 * pow(S, 90.0)) * (1.0 - Nuit);
C += (Ciel.Etoiles(D, Tour, B) * 0.5 * smoothstep(0.0, 0.2, Z) * (1.0 - PleineLune.a) + PleineLune.rgb * 1.2 + Ciel.Halo(D, normalize(Lune.xyz)) * float3(0.5, 0.7, 1.0)) * Nuit;
C = lerp(C, float3(1.6, 1.45, 1.1), smoothstep(0.99925, 0.9995, S));
// Les gros nuages ronds poses sur l'horizon.
float Az = atan2(D.y, D.x) / 6.2831853 * 40.0 + Temps * 0.004;
for (int I = 0; I < 2; ++I)
{
	float A = Az * (I == 0 ? 1.0 : 0.62) + I * 17.3, Pied = I == 0 ? 0.055 : 0.02;
	float Haut = (I == 0 ? 0.17 : 0.27) * smoothstep(0.44, 0.72, B.Fbm(float2(A * 0.42, 3.0 + I * 9.0)));
	float2 Q = float2(A, Z * 40.0 / 6.2831853 * (I == 0 ? 1.0 : 0.62));
	float3 Boule = L.Cases(Q * 1.6), Petite = L.Cases(Q * 3.9 + 5.0);
	float Bord = Haut - 0.055 * Boule.x - 0.022 * Petite.x + 0.030;
	float Dans = smoothstep(0.0, 0.006, Bord - (Z - Pied)) * smoothstep(-0.012, 0.004, Z - Pied + 0.012 * Petite.x) * step(0.012, Haut);
	float Jour = saturate((Z - Pied) / max(Haut, 0.02) * 0.9 + 0.55 - 0.75 * Boule.x + 0.30 * dot(D.xy, normalize(Soleil.xy)));
	float3 N = lerp(float3(0.50, 0.66, 0.88), float3(0.80, 0.89, 0.98), smoothstep(0.22, 0.34, Jour));
	N = lerp(N, float3(1.06, 1.04, 0.99), smoothstep(0.52, 0.64, Jour)) * NUAGE;
	C = lerp(C, lerp(N, C, I == 0 ? 0.22 : 0.0), Dans);
}
// Quelques nuages au-dessus de nous.
if (Z > 0.12)
{
	float2 Q = D.xy / (Z + 0.22) * 1.1 + Temps * 0.0012, V = normalize(Soleil.xy) * 0.11;
	float E[2];
	for (int K = 0; K < 2; ++K)
	{
		float2 U = Q + V * K;
		float Large = B.Value(U * 1.15 + 3.0) * 0.65 + B.Value(U * 2.6 + 8.0) * 0.35;
		E[K] = Large + 0.20 * (0.62 - L.Cases(U * 5.2).x) + 0.09 * (0.62 - L.Cases(U * 12.0 + 3.0).x);
	}
	float Dans = smoothstep(0.660, 0.672, E[0]) * smoothstep(0.12, 0.26, Z);
	float3 N = lerp(float3(0.66, 0.79, 0.94), float3(0.88, 0.94, 1.0), smoothstep(-0.05, -0.01, E[0] - E[1]));
	C = lerp(C, lerp(N, float3(1.10, 1.08, 1.03), smoothstep(0.03, 0.07, E[0] - E[1])) * NUAGE, Dans);
}
return lerp(C, float3(0.42, 0.47, 0.52) * lerp(1.0, 0.05, Nuit), Gris) * Force;
""".replace("NUAGE", "lerp(lerp(float3(1, 1, 1), float3(1.12, 0.70, 0.52), Bas), float3(0.05, 0.075, 0.13), Nuit)"), FLOAT3, sources, 0), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    finish(mat, "M_CielCartoon")


def toon_picture():
    mat = new_material("M_ImageCartoon")
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    where = [v for v in dir(unreal.BlendableLocation) if v.startswith("BL_")]
    unreal.log("Places possibles : " + str(where))
    mat.set_editor_property("blendable_location", getattr(unreal.BlendableLocation, "BL_SCENE_COLOR_BEFORE_BLOOM" if "BL_SCENE_COLOR_BEFORE_BLOOM" in where else "BL_BEFORE_TONEMAPPING"))
    def scene(kind, y):
        return node(mat, unreal.MaterialExpressionSceneTexture, -1000, y, scene_texture_id=kind)
    sources = {"Image": (scene(unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0, 0), "Color"), "Teinte": (scene(unreal.SceneTextureId.PPI_BASE_COLOR, 150), "Color"),
               "Fond": (scene(unreal.SceneTextureId.PPI_SCENE_DEPTH, 300), "Color"), "Pente": (scene(unreal.SceneTextureId.PPI_WORLD_NORMAL, 450), "Color")}
    out(custom(mat, """
float2 UV = GetDefaultSceneTextureUV(Parameters, 14), Pas = GetSceneTextureViewSize(14).zw;
float Z = Fond.r;
if (Z > 6000000.0) { return Image.rgb; }
// La lumiere en deux tons, avec un passage doux : l'ombre reste coloree.
float3 T = max(Teinte.rgb, 0.012);
float Lum = dot(Image.rgb, float3(0.3, 0.6, 0.1)) / dot(T, float3(0.3, 0.6, 0.1));
float Jour = smoothstep(0.80, 1.35, Lum);
float Voulu = lerp(max(Lum, 0.50) * 0.55 + 0.34, 2.15, Jour);
float Proche = 1.0 - smoothstep(300000.0, 900000.0, Z);
float3 C = Image.rgb * lerp(1.0, Voulu / max(Lum, 0.05), 0.72 * Proche);
C = lerp(C, C * float3(0.84, 0.95, 1.20), (1.0 - Jour) * 0.55 * Proche);
// Un trait fin autour des objets proches, de la couleur de l'objet en plus sombre.
float Epais = clamp(1.5 * GetSceneTextureViewSize(14).y / 1080.0, 1.0, 2.5), Bord = 0.0;
for (int I = 0; I < 4; ++I)
{
	float2 D = float2(I == 0 ? 1 : I == 1 ? -1 : 0, I == 2 ? 1 : I == 3 ? -1 : 0) * Pas * Epais;
	float ZD = SceneTextureLookup(UV + D, 1, false).r;
	float3 ND = SceneTextureLookup(UV + D, 8, false).rgb;
	Bord = max(Bord, smoothstep(0.045, 0.12, (ZD - Z) / Z * 1.0));
	Bord = max(Bord, 0.70 * smoothstep(0.60, 1.05, 1.0 - dot(ND, Pente.rgb)) * (1.0 - smoothstep(1200.0, 3500.0, Z)));
}
Bord *= (1.0 - smoothstep(2500.0, 12000.0, Z)) * step(Pente.b, 0.9995);
return lerp(C, C * float3(0.20, 0.18, 0.26), Bord * 0.85);
""", FLOAT3, sources, 0), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    finish(mat, "M_ImageCartoon")


def mist():
    # La brume : un regard qui avance vers chaque point de l'image, et traverse les nappes posees au fond des vallees (OffroadMap::MakeMist).
    mat = new_material("M_BrumeReel")
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    where = [v for v in dir(unreal.BlendableLocation) if v.startswith("BL_")]
    # Apres l'eau et la poussiere, pour qu'elles s'y noient aussi.
    mat.set_editor_property("blendable_location", getattr(unreal.BlendableLocation, "BL_SCENE_COLOR_AFTER_DOF"))
    def scene(kind, y):
        return node(mat, unreal.MaterialExpressionSceneTexture, -1000, y, scene_texture_id=kind)
    vector = lambda name, y, value: (node(mat, unreal.MaterialExpressionVectorParameter, -1000, y, parameter_name=name, default_value=value), "")
    sources = {"Image": (scene(unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0, 0), "Color"), "Fond": (scene(unreal.SceneTextureId.PPI_SCENE_DEPTH, 150), "Color"),
               "AP": (short(mat, node(mat, unreal.MaterialExpressionWorldPosition, -1200, 300), 300), ""), "Oeil": (short(mat, node(mat, unreal.MaterialExpressionCameraPositionWS, -1200, 400), 400), ""),
               "Temps": (node(mat, unreal.MaterialExpressionTime, -1000, 500), ""), "Carte": (table(mat, "Carte", 600, plain_picture(), unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR), ""),
               "Soleil": vector("Soleil", 700, unreal.LinearColor(0, 0, 1, 0)), "Lumiere": vector("Lumiere", 850, unreal.LinearColor(5, 4, 3, 0)), "Ciel": vector("Ciel", 1000, unreal.LinearColor(0.2, 0.3, 0.4, 0)),
               "Vallee": (scalar(mat, "Vallee", 0.0, 1150), ""), "Bois": (scalar(mat, "Bois", 0.0, 1250), "")}
    out(custom(mat, NOISE + BRUME, FLOAT3, sources, 0), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    finish(mat, "M_BrumeReel")


BRUME = """
struct FNappes
{
	// La carte : fond de la vallee, part de vallee ou d'eau, altitude du sol, foret. En metres.
	float4 Lire(Texture2D C, SamplerState S, float2 P)
	{
		float2 UV = float2((P.y - @OuterMinY) / 64.0 + 0.5, (P.x - @OuterMinX) / 64.0 + 0.5) / float2(522.0, 640.0);
		float4 V = C.SampleLevel(S, UV, 0);
		return float4(V.x * 4600.0 - 400.0, V.y, V.z * 4600.0 - 400.0, V.w);
	}
	// Sous le haut de la nappe, la brume est pleine. Au-dessus, elle s'eclaircit en S metres. Ceci en est la somme depuis le haut.
	float Somme(float H, float S) { return H < 0.0 ? H : S * (1.0 - exp(-H / S)); }
	float Plein(float H, float S) { return H < 0.0 ? 1.0 : exp(-H / S); }
	float Trajet(float H0, float H1, float S, float Long)
	{
		float D = H1 - H0;
		return abs(D) < 0.05 ? Long * Plein(0.5 * (H0 + H1), S) : Long * (Somme(H1, S) - Somme(H0, S)) / D;
	}
};
FNappes N;
float3 Rayon = (AP - Oeil) / 100.0;
float Bout = length(Rayon);
float3 V = Rayon / max(Bout, 0.01), E = Oeil / 100.0;
Bout = min(Bout, 30000.0);
const int Pas = 18;
float Pres = 6.0;
// Il n'y a de la brume que sous 2700 m : le regard ne cherche pas plus haut.
const float Haut = 1500.0;
if (V.z > 0.0) { Bout = E.z >= Haut ? 0.0 : min(Bout, (Haut - E.z) / max(V.z, 1e-4)); }
else if (E.z > Haut) { Pres = max(Pres, (Haut - E.z) / min(V.z, -1e-4)); }
if (Bout <= Pres * 1.05) { return Image.rgb; }
// Le decoupage du rayon change d'un pixel a l'autre et d'une image a l'autre : le lissage du jeu en fait la moyenne.
float Des = InterleavedGradientNoise(Parameters.SvPosition.xy, View.StateFrameIndexMod8);
float Depart = clamp(0.1 * Bout, Pres, Pres + 50.0), Milieu = lerp(Depart, Bout, 0.55), Raison = log(max(Milieu / Depart, 1.001)) / 12.0, Raison2 = log(max((Bout - Milieu) / 20.0, 1.001)) / 6.0;
float Cos = dot(V, Soleil), G = 0.62;
float Phase = 0.0796 * (1.0 - G * G) / pow(max(1.0 + G * G - 2.0 * G * Cos, 1e-3), 1.5) * 0.62 + 0.028;
float2 Vent = Temps * float2(1.6, 2.3);
float Reste = 1.0, T0 = Pres;
float3 Somme = 0;
float3 H0 = 0, W0 = 0;
for (int I = 0; I <= Pas + 1; ++I)
{
	// La brume se tient pres du sol : le regard fait des pas courts en partant, et de nouveau courts en arrivant.
	float T1 = I == 0 ? Pres : I == Pas + 1 ? Bout : I <= 12 ? Depart * exp(Raison * (I - 1 + Des)) : max(Milieu, Bout - 20.0 * exp(Raison2 * (Pas - I + 1 - Des)));
	float3 P = E + V * T1;
	float4 C = N.Lire(Carte, CarteSampler, P.xy);
	// Le haut des nappes ondule, par grandes vagues puis par plus petites, et derive avec le vent.
	float Vague = 0.0, Meche = 0.0, Banc = 1.0, Loin = smoothstep(700.0, 3200.0, T1);
	float3 H1 = 1000.0, W1 = 0.0;
	if (P.z < max(C.x + 420.0, C.z + 90.0)) { Vague = B.Fbm((P.xy + Vent) / 520.0); Meche = lerp(B.Fbm((P.xy + Vent * 1.7) / 120.0 + 31.0), 0.5, Loin); }
	float Mer = smoothstep(-250.0, -281.0, C.z);
	// Sur la grande eau, des bancs separes, qui s'arretent avant l'horizon.
	if (Mer > 0.01 && P.z < C.x + 420.0) { Banc = lerp(1.0, smoothstep(0.46, 0.66, 0.72 * B.Fbm((P.xy + Vent * 2.0) / 2900.0 + 7.0) + 0.28 * B.Fbm((P.xy + Vent * 2.0) / 640.0 + 3.0)) * (1.0 - smoothstep(8000.0, 24000.0, T1)) * (1.0 - smoothstep(13000.0, 25000.0, length(P.xy - float2(@OuterMinX + 20480.0, @OuterMinY + 16704.0)))), Mer); }
	H1 = P.z - float3(C.x + lerp(14.0, 40.0 + 170.0 * Banc, Mer) + 95.0 * Vague * Vallee + 26.0 * (Meche - 0.5), C.z + 9.0 + 34.0 * (Meche - 0.30), C.x + 210.0);
	// Troisieme part : un voile leger qui remplit la vallee, sans bord. Il s'arrete avant les sommets, qui en sortent nets.
	W1 = float3(C.y * Vallee * Banc * (1.0 - smoothstep(1300.0, 1500.0, P.z)) * smoothstep(0.22, 0.50, Vague + 0.35 * Vallee) / 230.0, C.w * Bois * lerp(smoothstep(0.42, 0.68, Meche), 0.26 * smoothstep(0.44, 0.70, Vague), Loin) / 110.0, Vallee * (1.0 - smoothstep(500.0, 1500.0, P.z)) * (1.0 - 0.85 * Mer) * (1.0 - 0.8 * smoothstep(5000.0, 20000.0, T1)) / 2600.0);
	if (I > 0)
	{
		float Long = T1 - T0;
		float3 W = 0.5 * (W0 + W1);
		float Epais = 0.0;
		if (W.x > 1e-6) { Epais += W.x * N.Trajet(H0.x, H1.x, 16.0, Long); }
		if (W.y > 1e-6) { Epais += W.y * N.Trajet(H0.y, H1.y, lerp(9.0, 45.0, Loin), Long); }
		if (W.z > 1e-7) { Epais += W.z * N.Trajet(H0.z, H1.z, 130.0, Long); }
		if (Epais > 1e-4)
		{
			// Une montagne entre la brume et le soleil ? Quatre regards vers lui, de plus en plus loin.
			float3 M = E + V * 0.5 * (T0 + T1);
			float Jour = 1.0;
			for (int J = 0; J < 4; ++J)
			{
				float Ecart = J == 0 ? 160.0 : J == 1 ? 480.0 : J == 2 ? 1300.0 : 3400.0;
				float3 Q = M + Soleil * Ecart;
				Jour = min(Jour, smoothstep(-0.05 * Ecart - 12.0, 0.03 * Ecart + 12.0, Q.z - N.Lire(Carte, CarteSampler, Q.xy).z));
			}
			// Au fond d'une nappe, moins de soleil arrive, et encore moins quand il est bas : le dessus brille, le reste bleuit.
			// On ne voit que le premier morceau : la profondeur compte jusque la ou le regard s'arrete.
			float Prof = W.x > 1e-6 ? max(0.5 * (H0.x + H1.x), -0.7 * abs(V.z) / W.x - 4.0) : 1000.0;
			float Colonne = W.x * (Prof < 0.0 ? 16.0 - Prof : 16.0 * exp(-Prof / 16.0));
			float Fonce = 0.16 + 0.84 * exp(-0.6 * Colonne / max(Soleil.z, 0.07));
			float3 Eclat = Lumiere * Phase * Jour * Fonce + Ciel * lerp(0.62, 1.0, Fonce);
			float Passe = exp(-Epais);
			Somme += Reste * (1.0 - Passe) * Eclat;
			Reste *= Passe;
			if (Reste < 0.01) { break; }
		}
	}
	T0 = T1; H0 = H1; W0 = W1;
}
return Image.rgb * Reste + Somme;
"""


def toon_water(name, still):
    mat = new_material(name)
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    world, color, time = common(mat)
    sources = {"WP": (world, ""), "VC": (color, ""), "Temps": (time, ""), "Flow": (node(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 300, coordinate_index=1), ""), "Eau": (scalar(mat, "Eau", 0.0, 400), "")}
    if still:
        code = """
float2 P = WP.xy / 100.0;
float3 V = L.Cases(P / 3.4 + float2(sin(Temps * 0.21), cos(Temps * 0.17)) * 0.6 + B.Fbm(P / 9.0) * 1.4);
float Reflet = smoothstep(0.045, 0.0, V.y - V.x) * smoothstep(0.45, 0.62, B.Fbm(P / 21.0 + Temps * 0.03));
return lerp(lerp(float3(0.020, 0.215, 0.290), float3(0.050, 0.370, 0.400), smoothstep(0.40, 0.60, B.Fbm(P / 60.0))), float3(0.62, 0.86, 0.88), Reflet * 0.65);
"""
    else:
        code = """
float2 P = WP.xy / 100.0, Sens = normalize(Flow + 1e-4);
float V = min(VC.g * 4.0, 2.5) * (1 + 1.1 * Eau), Fond = VC.r * 2.0;
float2 Q = float2(dot(P, Sens) - Temps * V, dot(P, float2(-Sens.y, Sens.x)));
float Filet = B.Fbm(Q * float2(0.55, 2.8)), Fin = B.Fbm(Q * float2(1.6, 6.0) + 9.0);
float3 C = lerp(float3(0.130, 0.480, 0.470), float3(0.030, 0.250, 0.330), smoothstep(0.10, 0.75, Fond));
C = lerp(C, C * 1.45, smoothstep(0.52, 0.58, Filet));
float Rive = 1.0 - smoothstep(0.03, 0.15, Fond);
C = lerp(C, float3(0.88, 0.95, 0.96), saturate(smoothstep(0.60, 0.66, Fin + 0.16 * Rive + 0.34 * VC.b) + Rive * smoothstep(0.40, 0.50, Fin)));
return lerp(C, float3(0.36, 0.42, 0.40), saturate(Eau * 1.2) * 0.7 * (1.0 - 0.6 * VC.b));
"""
    out(custom(mat, OBJET.split("float3 M =")[0] + code, FLOAT3, sources, 0), unreal.MaterialProperty.MP_BASE_COLOR)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 300, r=0.25), unreal.MaterialProperty.MP_ROUGHNESS)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 400, r=0.35), unreal.MaterialProperty.MP_SPECULAR)
    finish(mat, name)


# --- Plantes et pierres scannees ---------------------------------------------------------------------------------------------
def meadow_normal(mat, y):
    # La touffe penche de la moitie de la pente : le double de cette inclinaison est l'orientation du pre.
    lean = node(mat, unreal.MaterialExpressionTransform, -900, y, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE,
                transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    link(node(mat, unreal.MaterialExpressionConstant3Vector, -1200, y, constant=unreal.LinearColor(0, 0, 1, 1)), "", lean, "")
    return custom(mat, "float3 U = normalize(Penche); return normalize(2.0 * U.z * U - float3(0, 0, 1));", FLOAT3, {"Penche": (lean, "")}, y)


def scanned(name, leaves, grass=False, fir=False):
    mat = new_material(name)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("used_with_nanite", True)
    def sample(param, y, texture, kind):
        made = node(mat, unreal.MaterialExpressionTextureSampleParameter2D, -900, y, parameter_name=param)
        made.set_editor_property("texture", unreal.load_asset(texture))
        made.set_editor_property("sampler_type", kind)
        return made
    KINDS = unreal.MaterialSamplerType
    color = sample("Couleur", 0, "/Game/Decor/grass_medium_01/T_grass_medium_01_diff_2k", KINDS.SAMPLERTYPE_COLOR)
    rough = sample("Rugosite", 300, "/Game/Decor/grass_medium_01/T_grass_medium_01_rough_2k", KINDS.SAMPLERTYPE_MASKS)
    slope = sample("Relief", 600, "/Game/Decor/grass_medium_01/T_grass_medium_01_nor_gl_2k", KINDS.SAMPLERTYPE_NORMAL)
    own = fade(mat, 1800) if fir else None
    luck = own["Hasard"][0] if fir else node(mat, unreal.MaterialExpressionPerInstanceRandom, -900, 850)
    tint = node(mat, unreal.MaterialExpressionVectorParameter, -900, 950, parameter_name="Teinte", default_value=unreal.LinearColor(1, 1, 1, 1))
    where = (short(mat, node(mat, unreal.MaterialExpressionWorldPosition, -1200, 1500), 1500), "")
    eye = (short(mat, node(mat, unreal.MaterialExpressionCameraPositionWS, -1200, 1600), 1600), "")
    ground_tint = scalar(mat, "Sol", 0.0, 1050)
    made = custom(mat, NOISE + TEINTES + """
float2 P = AP.xy / 100.0;
float Haut = AP.z / 100.0 + @GarageAltM, Grand = B.Fbm(P / 85.0), Moyen = B.Fbm(P / 19.0 + 9.0);
float Alpe = smoothstep(1700.0, 2500.0, Haut + 400.0 * (Grand - 0.5));
float3 Vert = lerp(float3(0.64, 1.02, 0.36), float3(1.00, 1.02, 0.44), saturate(0.60 * Alpe + 1.2 * (Grand - 0.42)));
float G = dot(C, float3(0.3, 0.6, 0.1));
Vert = lerp(dot(Vert, float3(0.3, 0.6, 0.1)), Vert, 0.86);
return lerp(C, G * Vert * 1.08, Teinte.a) * Teinte.rgb * lerp(0.85, 1.18, Hasard) * lerp(0.75, 1.0, Moyen) * Te.Herbe(P);
""", FLOAT3, {"C": (color, "RGB"), "Teinte": (tint, "RGBA"), "Hasard": (luck, ""), "AP": where}, 0) if grass else custom(mat, NOISE + TEINTES + """
float2 P = AP.xy / 100.0;
float G = dot(C, float3(0.3, 0.6, 0.1));
float3 Ton = lerp(C, G.xxx, 1.0 - Teinte.a) * Teinte.rgb * lerp(float3(0.76, 0.81, 0.77), float3(1.08, 1.04, 0.94), Hasard);
""" + (VERTS + """
return lerp(Ton * Feuille, C * Teinte.rgb, Neutre);
""" if leaves else """
return lerp(Ton * lerp(float3(1, 1, 1), Te.Piste(P), Sol), C * Teinte.rgb, Neutre);
"""), FLOAT3,
                  {"Neutre": (scalar(mat, "Neutre", 0.0, 1150), ""), "C": (color, "RGB"), "Teinte": (tint, "RGBA"), "Hasard": (luck, ""), "AP": where, "Sol": (ground_tint, "")}, 0)

    out(made, unreal.MaterialProperty.MP_BASE_COLOR)
    out(custom(mat, "return lerp(R, 0.16 + 0.34 * R, Mouille);", FLOAT1, {"R": (rough, "R"), "Mouille": (scalar(mat, "Mouille", 0.0, 1250), "")}, 300), unreal.MaterialProperty.MP_ROUGHNESS)
    if not (grass or LIB.connect_material_property(slope, "RGB", unreal.MaterialProperty.MP_NORMAL)):
        raise RuntimeError("scan : liens")
    if grass:
        # Eclairee comme le pre qui la porte : sinon les touffes font des taches noires.
        mat.set_editor_property("tangent_space_normal", False)
        out(meadow_normal(mat, 700), unreal.MaterialProperty.MP_NORMAL)
        out(custom(mat, "return float3(0.0, 0.0, -45.0 * smoothstep(2600.0, 4400.0, length(AP - Oeil)));", FLOAT3, {"AP": where, "Oeil": eye}, 1700), unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 400, r=0.08 if grass else 0.25), unreal.MaterialProperty.MP_SPECULAR)
    if leaves:
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        mat.set_editor_property("two_sided", True)
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
        alpha = sample("Decoupe", 1100, "/Game/Decor/grass_medium_01/T_grass_medium_01_alpha_2k", KINDS.SAMPLERTYPE_MASKS)
        # De loin, la decoupe s'amincit dans les images reduites : on la regonfle.
        far = {"A": (alpha, "R"), "AP": (short(mat, node(mat, unreal.MaterialExpressionWorldPosition, -1200, 1300), 1300), ""), "Oeil": (short(mat, node(mat, unreal.MaterialExpressionCameraPositionWS, -1200, 1400), 1400), "")}
        whole = "saturate(A * lerp(1.0, 2.6, saturate(length(AP - Oeil) / 12000.0)))"
        out(custom(mat, FONDU + "return Grain >= Part || GetShadowReplaceState() ? " + whole + " : 0.0;", FLOAT1, dict(own, **far), 1300) if fir else custom(mat, "return " + whole + ";", FLOAT1, far, 1300), unreal.MaterialProperty.MP_OPACITY_MASK)
        out(custom(mat, "return C * float3(0.55, 0.65, 0.28);", FLOAT3, {"C": (made, "")}, 1200), unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    elif fir:
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        out(custom(mat, FONDU + "return Grain >= Part || GetShadowReplaceState() ? 1.0 : 0.0;", FLOAT1, dict(own, Oeil=eye), 1300), unreal.MaterialProperty.MP_OPACITY_MASK)
    finish(mat, name)


def dress(model, part, slots, leaves, tint=(1, 1, 1, 1), look=None, skin=None):
    # Une variante de materiau par scan, posee sur les emplacements dont le nom contient l'un de ces mots.
    folder = "/Game/Decor/" + model
    name = "MI_" + model + ("_" + part if part else "")
    path = folder + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    made = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    LIB.set_material_instance_parent(made, unreal.load_asset("/Game/Styles/" + (look or ("M_FeuillageReel" if leaves else "M_ScanReel"))))
    for param, key in (("Couleur", "_diff_"), ("Rugosite", "_rough_"), ("Relief", "_nor_"), ("Decoupe", "_alpha_")):
        for one in unreal.EditorAssetLibrary.list_assets("/Game/Decor/" + skin[0] if skin else folder, recursive=False):
            short_name = one.split(".")[-1]
            if short_name.startswith("T_") and key in short_name and (not part or "_" + (skin[1] if skin else part) + "_" in short_name):
                LIB.set_material_instance_texture_parameter_value(made, param, unreal.load_asset(one))
    LIB.set_material_instance_vector_parameter_value(made, "Teinte", unreal.LinearColor(*tint))
    unreal.EditorAssetLibrary.save_loaded_asset(made)
    count = 0
    for one in unreal.EditorAssetLibrary.list_assets(folder, recursive=False):
        mesh = unreal.load_asset(one)
        if isinstance(mesh, unreal.StaticMesh):
            nanite = mesh.get_editor_property("nanite_settings")
            if leaves and nanite.get_editor_property("shape_preservation") != unreal.NaniteShapePreservation.PRESERVE_AREA:
                nanite.set_editor_property("shape_preservation", unreal.NaniteShapePreservation.PRESERVE_AREA)
                mesh.set_editor_property("nanite_settings", nanite)
            for i, slot in enumerate(mesh.static_materials):
                if not slots or any(word in str(slot.material_slot_name).lower() for word in slots):
                    mesh.set_material(i, made)
                    count += 1
            unreal.EditorAssetLibrary.save_loaded_asset(mesh)
    unreal.log("MATERIAU OK : %s, %d emplacements" % (name, count))


# --- Bouffees de poussiere et de fumee -------------------------------------------------------------------------------
# Une vitre tournee vers la camera. L'image (epaisseur, pente des volutes) est fabriquee par le jeu, dans OffroadSpray.
BOUFFEE = """
float S, C; sincos(Tour * 6.2831853, S, C);
float2 P = UV - 0.5;
float2 Q = clamp(float2(C * P.x - S * P.y, S * P.x + C * P.y), -0.498, 0.498) + 0.5;
float2 Case = float2(fmod(Planche, 2.0), floor(Planche * 0.5));
float4 T = Texture2DSample(Nuages, NuagesSampler, (Q + Case) * 0.5);
// Elle se dechire en vieillissant, par ses bords les plus fins.
float Seuil = 0.05 + 0.60 * Age * Age;
float2 G = T.gb * 2.0 - 1.0;
float2 N = float2(C * G.x + S * G.y, C * G.y - S * G.x);
float Jour = saturate(dot(normalize(float3(N, 0.55)), SoleilVu.xyz) * 0.5 + 0.5);
"""
BOUFFEE_REEL = BOUFFEE + """
Voile = saturate((T.r - Seuil) / (1.0 - Seuil)) * Opacite;
return saturate(Teinte * lerp(1.0, lerp(0.78, 1.35, Jour), Volutes));
"""
BOUFFEE_CARTOON = BOUFFEE + """
// Un bord net et deux tons, comme le reste du dessin.
Voile = smoothstep(Seuil + 0.16, Seuil + 0.24, T.r) * saturate(Opacite * 1.9);
return saturate(Teinte * lerp(1.0, 1.45, smoothstep(0.50, 0.56, Jour)));
"""


def puff(name, code):
    mat = new_material(name)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    # Eclairee comme un nuage : a l'ombre d'une foret, la poussiere est a l'ombre.
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    own = [node(mat, unreal.MaterialExpressionPerInstanceCustomData, -1200, 100 * i, data_index=i, const_default_value=0.5) for i in range(9)]
    pair = node(mat, unreal.MaterialExpressionAppendVector, -1050, 0)
    link(own[0], "", pair, "A")
    link(own[1], "", pair, "B")
    tint = node(mat, unreal.MaterialExpressionAppendVector, -900, 0)
    link(pair, "", tint, "A")
    link(own[2], "", tint, "B")
    sources = {
        "UV": (node(mat, unreal.MaterialExpressionTextureCoordinate, -900, 100), ""),
        "Teinte": (tint, ""), "Opacite": (own[3], ""), "Planche": (own[4], ""), "Tour": (own[5], ""), "Age": (own[6], ""), "Volutes": (own[7], ""),
        "Nuages": (table(mat, "Nuages", 800, plain_picture(), unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR), ""),
        "SoleilVu": (node(mat, unreal.MaterialExpressionVectorParameter, -900, 960, parameter_name="SoleilVu", default_value=unreal.LinearColor(0.4, 0.6, 0.4, 0)), ""),
    }
    made = custom_many(mat, code, sources, [("Voile", FLOAT1)])
    # Fondue la ou elle touche le sol ou la jeep : pas de trait net.
    soft = node(mat, unreal.MaterialExpressionDepthFade, -100, 200, fade_distance_default=45.0)
    link(made, "Voile", soft, "Opacity")
    link(own[8], "", soft, "FadeDistance")
    output(made, "return", unreal.MaterialProperty.MP_BASE_COLOR)
    output(soft, "", unreal.MaterialProperty.MP_OPACITY)
    out(node(mat, unreal.MaterialExpressionConstant, -300, 400, r=1.0), unreal.MaterialProperty.MP_ROUGHNESS)
    finish(mat, name)


wanted = os.environ.get("OFFROAD_STYLES", "cartoon realiste").split()
if "cartoon" in wanted or "voiture" in wanted:
    bodywork("M_VoitureCartoon", VOITURE_CARTOON)
    pane("M_VitreCartoon")
if "realiste" in wanted or "voiture" in wanted:
    bodywork("M_VoitureReel", VOITURE_REEL)
    pane("M_VitreReel")
if "cartoon" in wanted or "piece" in wanted:
    machine("M_PieceCartoon", PIECE_CARTOON)
if "realiste" in wanted or "piece" in wanted:
    machine("M_PieceReel", PIECE_REEL)
if "cartoon" in wanted or "bouffee" in wanted:
    puff("M_BouffeeCartoon", BOUFFEE_CARTOON)
if "realiste" in wanted or "bouffee" in wanted:
    puff("M_BouffeeReel", BOUFFEE_REEL)
if "cartoon" in wanted or "sol" in wanted:
    ground("M_SolCartoon", SOL_CARTOON, False, True)
    ground("M_LointainCartoon", SOL_CARTOON, False, False)
if "cartoon" in wanted or "nuit" in wanted:
    thing("M_ObjetCartoon", OBJET_CARTOON, False)
    toon_sky()
if "realiste" in wanted or "brume" in wanted:
    mist()
if "realiste" in wanted or "nuit" in wanted:
    thing("M_ObjetReel", OBJET_REEL, True)
    real_sky()
if "cartoon" in wanted:
    toon_tree()
    toon_stone()
    toon_picture()
    toon_water("M_RiviereCartoon", False)
    toon_water("M_LacCartoon", True)
if "realiste" in wanted or "sol" in wanted:
    ground("M_SolReel", SOL_REEL, True, True)
    ground("M_LointainReel", SOL_REEL, True, False)
if "cartoon" in wanted or "herbe" in wanted:
    toon_grass()
if "realiste" in wanted or "herbe" in wanted:
    scanned("M_HerbeReel", True, True)
    dress("grass_medium_01", "", [], True, (2.3, 2.3, 2.3, 0.75), "M_HerbeReel")
    dress("grass_medium_02", "", [], True, (0.95, 0.95, 0.95, 0.75), "M_HerbeReel")
    dress("dandelion_01", "", [], True, (1.2, 1.2, 1.1, 0.0), "M_HerbeReel")
    dress("celandine_01", "", [], True, (1.2, 1.2, 1.1, 0.0), "M_HerbeReel")
if "realiste" in wanted:
    if "portraits" not in wanted:
        portraits()
        far_tree()
    scanned("M_FeuillageReel", True)
    scanned("M_ScanReel", False)
    scanned("M_SapinReel", True, fir=True)
    scanned("M_EcorceReel", False, fir=True)
    dress("boulder_01", "", [], False, (2.2, 2.25, 2.3, 0.12))
    dress("rock_moss_set_01", "", [], False, (4.6, 4.65, 4.7, 0.20))
    dress("tree_stump_01", "", [], False)
    dress("fir_sapling_medium", "branches", ["branch", "bark", "trunk"], False, (1, 1, 1, 1), "M_EcorceReel")
    dress("fir_sapling_medium", "twigs", ["twig", "leaves", "needle"], True, (0.40, 0.52, 0.42, 1.0), "M_SapinReel", ("fir_tree_01", "twig"))
    dress("fir_tree_01", "bark", ["bark", "trunk", "branch"], False, (1, 1, 1, 1), "M_EcorceReel")
    dress("fir_tree_01", "twig", ["twig", "leaves", "needle"], True, (0.40, 0.52, 0.42, 1.0), "M_SapinReel")
unreal.log("STYLES FINIS")
