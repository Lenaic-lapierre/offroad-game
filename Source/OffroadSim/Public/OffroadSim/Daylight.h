#pragma once

// L'heure qu'il est, et ou sont le soleil et la lune au-dessus du val d'Anniviers.
// Rien ici ne parle a Unreal : le jeu lit ces nombres et eclaire la scene.
namespace offroad
{
	// Un astre : sa hauteur au-dessus de l'horizon plat, et sa direction (X vers le sud, Y vers l'ouest, Z vers le haut).
	struct Heaven
	{
		double HeightDeg = 0.0;
		double Dir[3] = { 0, 0, 1 };
	};

	// Une journee de debut septembre : le soleil se leve vers 7 h et se couche vers 20 h, a l'heure d'ete.
	OFFROADSIM_API Heaven SunAt(double Hour);
	// Une lune presque pleine : elle se leve un peu avant le coucher du soleil et passe la nuit dans le ciel.
	OFFROADSIM_API Heaven MoonAt(double Hour);
	// 0 : plein jour. 1 : nuit noire. Entre les deux : le crepuscule.
	OFFROADSIM_API double NightAt(double Hour);
	// De combien le ciel etoile a tourne autour de l'etoile polaire, en radians.
	OFFROADSIM_API double StarTurn(double Hour);

	constexpr double LatitudeDeg = 46.2;

	class OFFROADSIM_API DayClock
	{
	public:
		// Une partie neuve commence le matin, quand les ombres sont encore longues.
		static constexpr double StartHour = 8.5;
		// Une journee entiere dure 53 minutes de jeu. Le matin et le soir, quand la lumiere est rasante, le temps passe
		// deux fois moins vite qu'a midi, ou le soleil aplatit tout. La nuit est courte.
		static constexpr double GoldenHourS = 240.0;
		static constexpr double DayHourS = 110.0;
		static constexpr double NightHourS = 75.0;

		// Vitesse du temps : 0 = arrete, 1 = normal.
		static constexpr double FastPace = 30.0;

		double Hour = StartHour;   // 0 a 24
		double Pace = 1.0;

		void Step(double Dt);
		// N'importe quel nombre d'heures, ramene entre 0 et 24. Une valeur illisible ne change rien.
		void Set(double NewHour);
		void SetPace(double NewPace);
		// Chez un invite : suit l'heure de l'hote sans a-coups. Un grand ecart est repris d'un coup.
		void Follow(double HostHour, double HostPace);
		static double SecondsPerHour(double AtHour);
	};
}
