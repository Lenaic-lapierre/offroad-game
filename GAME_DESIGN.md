# Projet Offroad : document de conception

Version 0.7, 30 décembre 2026. Titre provisoire.

Les passages marqués **[idée]** sont des ajouts proposés, à garder ou à jeter. Tout le reste est décidé, mais pas forcément codé : la section 11 liste ce qui reste à faire.

## 1. Le jeu en bref

> À plusieurs dans un vieux 4x4, on traverse des paysages magnifiques et difficiles. L'un conduit, l'autre descend le guider. On rapporte des pièces trouvées en route, on les monte soi-même au garage, et on va un peu plus loin la fois suivante.

- **Genre** : exploration offroad coopérative, avec simulation mécanique
- **Monde** : une seule grande carte ouverte, le val d'Anniviers revisité, entouré par la mer
- **Image** : réaliste
- **Joueurs** : 1 à 4, coop en ligne
- **Ton** : calme et contemplatif, avec des passages vraiment difficiles
- **Plateforme** : PC

### Les quatre piliers

Toute nouvelle idée doit servir au moins un pilier. Sinon, elle attend.

1. **Le terrain est l'adversaire.** Pas d'ennemis ni de chrono. La difficulté vient de la boue, de la pente, des rochers et de l'eau.
2. **On passe ensemble.** Descendre guider le conducteur aide réellement, ce n'est pas décoratif.
3. **La mécanique se touche.** Une pièce est un objet : on la trouve, on la porte, on lui fait de la place, on la monte.
4. **Le paysage est la récompense.** La lumière, la météo et les points de vue donnent envie d'aller voir plus loin.

**Rien n'oblige à être deux.** Aucune tâche ne demande deux joueurs. À plusieurs, on va plus vite ou on s'organise mieux, mais tout se fait aussi seul.

## 2. La boucle de jeu

1. **Préparer** : choisir sa destination sur la carte et remplir le coffre.
2. **Rouler** : lire le terrain, choisir sa ligne, régler la pression des pneus.
3. **Franchir** : descendre, guider, treuiller, poser des plaques, déplacer des pierres.
4. **Découvrir** : un point de vue, une épave, une grange, une pièce rare.
5. **Rapporter** : tout ne rentre pas dans le coffre, il faut choisir.
6. **Monter** : au garage, démonter ce qui gêne et installer la nouvelle pièce.
7. **Repartir** : un passage impossible hier devient faisable.

## 3. Le guidage

C'est ce qui peut rendre le jeu unique, à une condition : **le conducteur ne doit pas tout voir**. Avec une caméra libre derrière la voiture, personne ne descendra jamais guider.

- **Conduite en vue intérieure.** Le capot cache les roues et les obstacles proches. On peut se pencher par la fenêtre.
- **Le guide à pied** voit les roues, les ponts et la garde au sol.
- **Le guide parle.** Les joueurs sont en vocal de leur côté : pas de gestes ni d'emotes dans le jeu.
- **Sonder** : le guide marche dans la boue ou le gué pour tester la profondeur avec un bâton.
- **Baliser** : planter des piquets de couleur visibles depuis le siège. En solo, on repère à pied, on balise, puis on conduit. Les piquets voyagent sur le toit, attachés en fagot.
- **De côté, sans urgence** : une voix de proximité couverte par le bruit du moteur, et une paire de talkies à trouver. C'est de l'ambiance, le jeu s'en passe.

**Une seule jeep pour tout le monde.** Si chacun avait sa voiture, chacun resterait dedans.

## 4. Physique du véhicule et des terrains

### Ce qu'il faut simuler

| Système | Effet ressenti par le joueur |
|---|---|
| Suspension et débattement | Une roue se lève et perd sa motricité |
| Différentiels libres ou bloqués | Bloquer aide à franchir, mais la voiture tourne mal |
| Gamme courte, régime, couple | On grimpe lentement sans caler |
| Pression des pneus | Basse : plus d'adhérence, mais plus de risque de déjanter ou de crever |
| Masse et centre de gravité | Un coffre trop chargé ou un toit lourd fait basculer |
| Températures | Le moteur chauffe si on force longtemps |
| Treuil et sangles | On se tire d'un arbre ou d'un rocher |

### Les terrains

| Terrain | Comportement | Bonne réponse |
|---|---|---|
| Boue | On s'enfonce, les ornières restent | Élan régulier, pneus à crampons, plaques |
| Sable | Les roues creusent si elles patinent | Dégonfler, ne pas s'arrêter |
| Rocher | Très adhérent, mais risque sous la caisse | Lenteur, guidage précis |
| Neige | S'enfonce puis se tasse, glace dessous | Chaînes, traces déjà faites |
| Gué | Le courant pousse, la jeep s'allège, le moteur peut se noyer | Sonder, entrer doucement, schnorkel |
| Gravier et terre | Roulant, glisse en pente | Repos et contemplation |

### Approche technique

- Un modèle de roue écrit sur mesure, calculé à pas fixe et plus rapide que l'affichage.
- Pour les sols mous, deux formules classiques de terramécanique :
  - enfoncement (Bekker) : `p = (kc/b + kφ) · zⁿ`
  - adhérence maximale (Mohr-Coulomb) : `F = c·A + N·tan φ`
- Le pneu se comporte comme une brosse élastique : il se tord un peu, puis glisse au-delà de cette adhérence. La jeep tient ainsi à l'arrêt dans une pente.
- Chaque sol devient une petite liste de paramètres réglables : cohésion, frottement, enfoncement, humidité.

### Un sol vivant

**La terre est un seul sol, et l'eau décide de tout.** Elle passe sans palier de la croûte dure à la boue presque liquide.

| Terre | Eau | Creuser 10 cm, pied au plancher | Pente max en 4x4 | En 4x4 à 0,6 bar |
|---|---|---|---|---|
| Sèche | 0 % | 25 s | 32° | 35° |
| Humide | 35 % | 14 s | 27° | 32° |
| Grasse | 50 % | 8 s | 20° | 26° |
| Boue | 70 % | 6 s | 8° | 12° |
| Boue liquide | 85 % | 4 s | 3° | 7° |
| Boue liquide | 100 % | 2,6 s | bloqué | 0°, et 4° avec des crampons |

- **La pluie** mouille le sol en 2 à 3 minutes, et il met environ 15 minutes à sécher. Les creux déjà boueux deviennent presque liquides, les hauteurs restent praticables.
- **Le sable fait l'inverse** : mouillé, il porte mieux.
- **Le rocher et le gravier mouillés glissent** un peu plus.

**Le sol garde la trace de chaque passage, pour toujours.**

- La roue tasse une partie de la terre et repousse le reste en bourrelets. Une roue qui patine en jette derrière elle.
- Repasser dans une ornière l'approfondit, mais on y roule mieux. Ses bords guident la roue.
- La bosse entre deux ornières profondes peut toucher les arbres de transmission, qui la rabotent.
- Sur terre ferme, la trace reste intacte. Dans la boue liquide, les bords s'affaissent et la trace se referme presque en une minute.
- Les pas du joueur marquent aussi le sol.

**Trois niveaux de détail**, pour rester fluide :

| Où | Grille | Ce qu'on voit |
|---|---|---|
| Autour de la jeep et sur les traces fraîches | 5 cm | Bords, bourrelets et crampons |
| Traces anciennes et éloignées | Gardées à 10 cm, dessinées à 20 cm | La forme de l'ornière |
| Jamais visité | 1 m | Le terrain d'origine |

### L'eau

Une rivière coupe la vallée. Le gué de galets fait 36 cm par temps sec et environ 74 cm pendant la crue. Ailleurs, il y a plus d'un mètre d'eau.

| Profondeur | La jeep s'allège de | Effet d'un courant de 1,5 m/s |
|---|---|---|
| 40 cm | 150 kg | Presque rien |
| 60 cm | 270 kg | On corrige au volant |
| 80 cm | 640 kg | Le courant pousse fort |
| 1 m et plus | 980 kg | La jeep est emportée |

- **Le moteur se noie** si l'eau atteint la prise d'air, à 98 cm. En roulant, la jeep pousse une vague devant elle : on passe 90 cm au pas, mais seulement 55 cm à 15 km/h.
- Un moteur noyé redémarre après 8 secondes au sec, avec une petite usure.
- La caisse se remplit peu à peu : plus on reste, moins on flotte.
- **[idée]** Un schnorkel à trouver, pour relever la prise d'air.
- On sonde le gué à pied, avec un bâton, avant de passer.

**Règle d'arbitrage** : quand le réalisme et le plaisir s'opposent, on garde ce que le joueur peut comprendre. Il doit toujours savoir *pourquoi* il est coincé.

## 5. Se faire un chemin

- Treuiller avec un vrai choix du point d'ancrage
- Poser des plaques de désensablage, des planches ou des bûches, puis penser à les récupérer. Planches et bûches voyagent sur le toit.
- Une planche porte la roue dès que le pneu la touche, même à moitié. Plantée dans le sable en traction, pied au plancher : 0,3 m en 6 secondes sans planche, 10 à 18 m avec une planche sous chaque roue avant. Une seule planche ne suffit pas : l'autre roue patine, ou la jeep pivote et glisse à côté.
- Empiler des pierres et des branches pour combler un trou
- Tronçonner un arbre tombé
- Un passage aménagé reste dans le monde. La piste devient peu à peu la vôtre.

**Rester coincé n'est jamais une punition définitive.** En dernier recours, on appelle une dépanneuse : on rentre au garage, mais le butin du coffre reste sur place, à récupérer.

## 6. Porter et ranger

### Sur le joueur

- **Les mains** : un seul objet à la fois, de n'importe quelle taille
- **Le sac à dos** : une grille de 6 × 7, comme dans Tarkov
- **Les poches** : 4 emplacements d'une case
- **La ceinture** : 3 emplacements pour la lampe, la carte ou le talkie

La touche **I** ouvre l'inventaire :

```
  SAC À DOS            POCHES            DANS LES MAINS
  . . . . . .          [ ][ ][ ][ ]
  . . . . . .                                [▣]
  . . . . . .          CEINTURE
  . . . . . .          [lampe][carte][ ]
  . . . . . .
  . . . . . .
  . . . . . .
```

- L'objet tenu occupe **une seule case** à droite. Dès qu'on le fait glisser, il prend **sa vraie taille**.
- Un refus laisse l'objet dans les mains et dit pourquoi.
- Le coffre s'ouvre avec E, derrière la jeep, en le regardant. I n'ouvre que le sac.
- Si on ouvre le coffre avec un objet en main, la grille du coffre remplace celle du sac. Tab permet de repasser au sac.
- On ne peut ni conduire ni courir avec un gros objet dans les mains. Déjà fait, sauf pour un objet long mais léger : on court encore avec une planche.

### Sur le toit

**E en regardant le toit** y attache ce qu'on porte. Mains vides, E prend l'objet regardé, qui est entouré à l'écran. Si on ne regarde aucun objet, il ne se passe rien.

Le toit a deux barres, à gauche et à droite. Un objet doit être **assez long pour s'attacher aux deux**.

| Règle | Valeur de départ |
|---|---|
| Longueur minimale | 125 cm |
| Longueur maximale | 220 cm |
| Place disponible, de l'avant à l'arrière | 150 cm, chaque objet prend sa largeur |
| Charge maximale | 90 kg |

L'arbre de transmission, les planches et les bûches passent. Un jerrican est trop court. Charger le toit relève le centre de gravité.

### Dans le véhicule

Le coffre et la boîte à gants sont aussi des grilles. Le poids et la position des objets comptent dans la physique du véhicule.

### Exemple : un coffre de 10 × 6

| Lettre | Objet | Taille | Cases |
|---|---|---|---|
| B | Boîte de vitesses trouvée | 5 × 3 | 15 |
| R | Roue de secours | 3 × 3 | 9 |
| J | Jerrican | 2 × 3 | 6 |
| O | Boîte à outils | 3 × 2 | 6 |
| C | Cric | 2 × 2 | 4 |
| S | Sangles et manilles | 2 × 2 | 4 |
| T | Turbo trouvé | 2 × 2 | 4 |
| P, Q | Deux plaques | 5 × 1 | 10 |

```
B B B B B R R R J J
B B B B B R R R J J
B B B B B R R R J J
O O O C C S S T T .
O O O C C S S T T .
P P P P P Q Q Q Q Q
```

Le coffre est plein à 58 cases sur 60. Pour prendre un radiateur en plus, il faut laisser quelque chose. **Abandonner la roue de secours pour une belle pièce** est exactement le genre de décision que le jeu doit créer.

- **Boîte à gants** (4 × 2) : carte, lampe, fusibles, kit de mèches, appareil photo. Accessible sans descendre.
- **Bloc moteur nu** : rentre dans un coffre vide, et le remplit presque. Il pèse de 110 à 175 kg, donc il faut un palan pour le lever.
- **Moteur complet** : ne se transporte pas. On ramène le bloc et les pièces, puis on assemble au garage.

### Le poids

Chaque objet a une masse, et sa position compte. La jeep s'affaisse, penche et bascule en fonction de ce qu'elle porte.

| Chargement | Masse | Poids sur l'avant | Bascule sur le côté à |
|---|---|---|---|
| Jeep d'origine | 1 453 kg | 53 % | 47,1° |
| Bloc V8 dans le coffre | 1 628 kg | 47 % | 45,6° |
| Trois bûches sur le toit | 1 525 kg | 54 % | 44,8° |
| Moteur V8 monté | 1 538 kg | 56 % | 46,8° |

- **En traction, charger le coffre fait perdre de l'adhérence** : l'avant s'allège.
- Le joueur soulève 40 kg. Au-delà, il faut un palan : celui du garage, ou un **palan portable** attaché sur le toit. Porter à deux est abandonné, pour rester simple.
- Plus on porte lourd, plus on marche lentement.

## 7. La mécanique

### La jeep de départ

**Il n'y a qu'un seul modèle de voiture dans le jeu.** Toutes les pièces sont dessinées pour elle. C'est une vieille jeep 4x4, d'environ 1 450 kg, **complète mais usée**. Elle roule tout de suite : à nous de l'améliorer. Fait le 30 décembre 2026 : ses pièces sont à environ 80 %, le moteur donne 83 ch au lieu de 89, et elle monte les mêmes pentes que neuve.

**Pas de quête.** Décidé le 30 décembre 2026 : le jeu ne donne aucun objectif et n'indique aucune direction. C'est purement le joueur qui décide où il va. Ce qui l'attire, c'est ce qu'il voit : un sommet, une épave, un alpage au loin.

Une pièce longue comme un arbre de transmission reste une petite expédition : elle ne rentre ni dans le sac, ni dans le coffre, il faut la porter jusqu'à la jeep et l'attacher sur le toit.

Pente maximale franchie depuis l'arrêt, mesurée dans la simulation :

| | Rocher | Gravier | Boue | Sable |
|---|---|---|---|---|
| Traction, si l'arbre arrière casse | 20° | 14° | bloquée à plat | 0° |
| 4x4 | 42° | 31° | 3° | 14° |
| 4x4, pneus dégonflés à 0,6 bar | 42° | 31° | 9° | 18° |

**L'élan compte.** Les roues arrière roulent dans les traces des roues avant, donc une jeep lancée va loin. Seul le cœur de la cuvette, presque liquide, arrête une traction. En 4x4, on passe si on ne s'arrête pas. Le sable se traverse en traction, avec un pied léger.

**Ce qu'on peut déjà trouver**, au bord des pistes. Plus c'est loin et raide, meilleure est la pièce.

| Où | Quoi |
|---|---|
| L'épave, sur la piste de Mission | Un arbre arrière et un piston |
| Zinal | Un radiateur renforcé |
| St-Luc | Un petit turbo |
| Tignousa, au-dessus de St-Luc | Quatre ressorts rehaussés |
| Sorebois, au-dessus de Zinal | Une admission grand débit |
| Grimentz | Un bloc 6 cylindres, sa culasse et six pistons forgés |

### Les pièces et leurs qualités

Fait le 1er janvier 2027. Le jeu compte **101 pièces différentes**, toutes dessinées, avec leurs propres statistiques.

**Trois niveaux** : d'origine, renforcé, sport. L'usure s'ajoute : sous 70 %, une pièce est « usée ». Elle rouille à vue d'œil et perd de ses qualités.

| Famille | Ce qui existe | Ce que cela change |
|---|---|---|
| Moteurs | V4 1,6 et 2,3 L, V6 2,8 et 3,5 L, V8 4,7 et 6,2 L, plus les 4, 6 et V8 d'avant, chacun d'origine ou sport | Puissance, couple, régime, poids |
| Pistons | 84, 92, 98 et 101 mm, d'origine, forgés ou sport | Résistance au turbo |
| Ressorts | Souple, origine, ferme, rehaussé, grand franchissement, sport | Raideur et hauteur de caisse |
| Amortisseurs | Origine, renforcé, sport | Tenue sur les bosses |
| Freins | Origine, renforcé, sport | Force, et résistance à la chaleur. Trop chauds, ils freinent moins |
| Boîte et transfert | Trois de chaque. La boîte sport a six rapports | Vitesse, accélération, force en montée |
| Pneus | Neuf, dont crampons, hiver, clouté, rallye et lisse | Chaque pneu a son sol |
| Chaînes | À neige et renforcée | Une par roue, à la main, sans outil ni cric |

**La voiture tout en sport**, mesurée dans la simulation :

| | Poids | Puissance | 0 à 100 km/h | Vitesse maximale | Arrêt depuis 100 km/h |
|---|---|---|---|---|---|
| Jeep d'origine | 1 467 kg | 89 ch | 15,4 s | 136 km/h | 58 m |
| Sport, V4 1,6 L turbo | 1 286 kg | 328 ch | 3,7 s | 213 km/h | 41 m |

**Pente maximale en 4x4 sur la neige** : pneus d'origine 8°, hiver 17°, cloutés 22°, chaînes 26°, chaînes renforcées 29°. Dans la boue, les chaînes aident aussi. Sur le rocher, elles font perdre : 30° au lieu de 42°. À 90 km/h sur la route, une chaîne casse en trois à huit minutes.

### La place des pièces

Contre la cour du garage, une place plate expose toutes les pièces, de la plus usée à la meilleure, avec leur étiquette. En visant une pièce, on voit sa fiche. **E** la prend, **E** la remet. Un moteur complet va directement sur l'établi du garage. On y prend autant d'exemplaires qu'on veut : c'est un lieu d'essai, à revoir quand les pièces seront réparties sur la carte.

### Le moteur en pièces détachées

Un moteur est un **bloc** sur lequel on monte tout le reste. Le bloc fixe le nombre de cylindres, et **chaque cylindre a son propre piston**, avec son usure.

| Pièce | Ce qu'elle change | Où la monter |
|---|---|---|
| Bloc (4, 6 ou 8 cylindres) | Cylindrée, couple, poids sur l'avant | Établi, bloc nu |
| Pistons | Compression, résistance au turbo | Établi, culasse retirée |
| Culasse | Va avec un seul bloc | Garage |
| Admission | Laisse entrer plus d'air, surtout utile aux gros moteurs | Partout, avec la boîte à outils |
| Échappement | Laisse sortir plus d'air | Partout, avec la boîte à outils |
| Turbo | Plus de puissance, plus de chaleur et de pression | Partout, avec la boîte à outils |
| Radiateur renforcé | Permet de garder un gros moteur au frais | Partout, avec la boîte à outils |

| Moteur | Poids | Couple | Puissance |
|---|---|---|---|
| 4 cylindres d'origine | 156 kg | 204 Nm | 89 ch |
| 4 cylindres, petit turbo | 163 kg | 276 Nm | 111 ch |
| 6 cylindres, admission d'origine | 224 kg | 318 Nm | 120 ch |
| 6 cylindres, admission grand débit | 220 kg | 327 Nm | 148 ch |
| V8, admission grand débit | 241 kg | 423 Nm | 184 ch |
| V8, gros turbo, pistons forgés | 252 kg | 732 Nm | 267 ch |

- **Les pistons doivent correspondre au bloc.** Le 4 et le 6 cylindres partagent les mêmes, pas le V8.
- **Un piston mort sur quatre** enlève un quart de la puissance. Un piston neuf la rend.
- **Un gros turbo casse des pistons d'origine** : sur un V8, il leur reste 7 % après 10 minutes à pleine charge. Des pistons forgés tiennent sans s'user.
- **Un petit moteur ne lance pas un gros turbo** : il n'avale pas assez d'air à bas régime.

### La conduite

- **La boîte est manuelle.** En montée, garder un rapport trop long fait perdre la vitesse : il faut rétrograder. La boîte refuse un rapport qui ferait trop monter le régime.
- **Une roue qui patine ne dirige plus.** Au clavier, une touche ne se dose pas. Volant braqué, le jeu relève donc un peu le pied quand les roues avant patinent. En ligne droite, il ne corrige rien.
- **La difficulté vient du terrain, pas d'une jeep qui répond mal.** Les rochers sur la piste et la montée finale font passer les bosses d'un côté à l'autre : une roue se soulève. Dans la montée, il faut bloquer les différentiels.

### La vie sur la piste

Le 30 décembre 2026, Lénaïc trouve la conduite « pas très vivante, pas très offroad ». Mesure faite : autour de Vissoie, 81 % du trajet remuait les roues de moins de 3 cm. C'était presque une route.

**La piste de Vissoie à Mission (3 km) sert d'essai.** Les autres sont encore lisses, elles suivront quand celle-ci plaira.

- **Ornières irrégulières** : deux sur 40 % du trajet, une seule sur 30 %, aucune là où le sol est dur et caillouteux. Plus profondes dans les montées et les zones humides (20 cm au plus), une fois et demie plus larges dans les virages. Une bande d'herbe au milieu par endroits, et la piste est plus étroite.
- **Trous** d'un seul côté, **dévers**, et **saignées** creusées en biais par l'eau : les roues y descendent l'une après l'autre.
- **Pierres prises dans le sol** : les roues montent dessus. Des flaques de boue dans les creux plats.
- **Hors piste**, le sol reste aussi dur qu'avant (décidé après une vidéo de véhicule en hors piste), mais il a des petites bosses et des mottes.
- **La tête du conducteur bouge** : elle encaisse les bosses et part en avant au freinage. Réglage « Secousses de la caméra » dans le panneau O, de 0 à 150 %.

| Mesuré à 25 km/h | Piste lisse | Piste abîmée |
|---|---|---|
| Roulis | 4°/s | 14 à 15°/s |
| Mouvement des roues | 1,7 cm | 3,6 à 3,8 cm |
| Usure des pièces | aucune | aucune |

**Remarque du 30 décembre 2026, dans la nuit :** « je trouve que le sol est encore plat ». Les pistes hors des routes d'essai le sont encore, c'est la première cause à écarter. Puis, après avoir roulé sur la piste abîmée : « encore un peu trop lisse, il faudrait presque modéliser tous les cailloux qui sont sur l'image, mais pas trop haut pour que ce soit quand même plutôt lisse ». Donc : **chaque caillou de la photo ressort vraiment du sol**, de quelques centimètres au plus, sans secouer la jeep. D'abord sur les routes d'essai.

Fait le même soir, sur la piste abîmée, le béton cassé, et un peu sur les sentiers :

- **Une centaine de petits cailloux par mètre carré**, de 3 à 12 cm de large. Ce sont de vraies pierres scannées, posées à plat et à moitié enterrées : elles dépassent de 1 à 3 cm. Les roues ne les sentent pas, seuls les cailloux de 10 à 30 cm secouent la jeep.
- **Ils descendent avec le sol** quand une roue creuse une ornière. L'herbe aussi.
- **Pas de ligne au loin** : les plus petits s'effacent à 21 m, les moyens à 31 m, les autres à 44 m. La photo du sol prend peu à peu leur ton.
- **[à décider]** Les étendre à toutes les pistes de la carte.

Trouvé en même temps : **des marches aux carrefours**, jusqu'à 2,4 m de haut, à 39 raccords de pistes sur 40. Chaque piste y gardait sa propre pente. Elles se fondent maintenant sur 7 m, avec une vérification automatique.

**La zone d'essai, au sud de Mission.** Demandée le 30 décembre 2026 : deux sentiers bien différents, qui forment une boucle au bout de la piste d'essai. Quatre boutons du panneau O y envoient la jeep : « Essai : piste abîmée », « Essai : forêt », « Essai : pierrier » et « Essai : béton ».

| Sentier | Longueur | Ce qu'on y trouve | Mesuré |
|---|---|---|---|
| Forêt | 900 m, monte de 100 m | Terre brun foncé, presque pas de cailloux mais des pierres moyennes et grosses (jusqu'à 22 cm de haut), racines en travers, ornières jusqu'à 25 cm, sapins au bord | À 15 km/h : roulis 10°/s, dévers jusqu'à 20° |
| Pierrier | 370 m, au bord de la Navisence, puis une épingle et une remontée à 27 % | Rien que des pierres, jusqu'à 32 cm de haut. On choisit sa ligne : elles sont plus rares sur les côtés | À 5 km/h : roulis 17°/s, une roue en l'air 5 % du temps |

- Dans la remontée du pierrier, le pilote automatique restait bloqué en gamme longue, sans blocages. Avec la gamme courte (L) et des pierres un peu plus petites, il passe à 5 km/h, même sans les blocages (B).
- **Il faut l'arbre arrière.** Avec l'avant seul, comme au début du jeu, la jeep traverse le plat du pierrier mais ne monte ni le sentier de forêt ni la sortie du pierrier. L'arbre est à l'épave, sur la même route, à 400 m de Vissoie.
- Les pierres et les racines sont de vrais obstacles : les roues montent dessus, ce n'est pas qu'une image.
- Les tracés sont dans le code (`World::AddPaths`), pas dans le fichier de la carte : en ajouter un ne demande que quelques points.
- La forêt a été épaissie de 15 à 30 m autour du sentier, là où la photo montre des trouées.
- **[idée]** Si ces deux sentiers plaisent, en mettre ailleurs : la forêt pour les niveaux 2 et 3, le pierrier pour les niveaux 3 et 4.

**Consigne du 30 décembre 2026 : on perfectionne ces routes d'essai avant d'en mettre partout.** Retours de Lénaïc après essai : le sol est « assez plaisant », il aime la route en terre. Ses demandes, faites le même jour :

- **La jeep se retourne moins.** Le poids de la caisse est 20 cm plus bas. Sur 42 essais (volant à fond d'un côté puis de l'autre, 20 à 45 km/h) : 2 tonneaux avant, aucun maintenant, et elle penche de 21° en moyenne au lieu de 25°. Limiter le volant selon la vitesse aggravait les choses, une barre stabilisatrice n'aidait presque pas : rien de cela n'a été gardé.
- **La largeur varie** : de 1,5 à 5,3 m sur la piste, de 1,5 à 4,2 m en forêt. La jeep fait 1,65 m d'un pneu à l'autre : 9 passages de la piste et 4 de la forêt sont plus étroits qu'elle. Là, un talus d'un côté et un bord affaissé de l'autre : la roue qui déborde monte ou descend.
- **Des creux larges et peu profonds** : 2,5 à 6 m de long, 8 à 16 cm de profondeur, fond presque plat, environ tous les 20 m.
- **De vraies flaques**, sur la terre et le gravier (voir plus bas).
- **[plus tard]** Des passages où l'on roule avec une roue dans le vide.

**Retours du 30 décembre 2026, au soir** : « c'est agréable ». Il demande :

- **De vrais cailloux de 10 à 30 cm.** Il manquait bien cette taille : 0,09 pierre en relief par m² sur la piste, le reste était une photo avec un effet de profondeur.
- **Des teintes de sol qui varient**, sur les chemins comme en forêt. C'était partout exactement la même.
- **Une route en béton avec des nids-de-poule** : plus on est loin d'un village, plus il y en a.
- **Du béton aussi dans chaque village**, pour calmer la conduite avant de retrouver la piste.
- **[le chantier suivant]** La lumière et les particules : voir « La lumière, la nuit et l'eau » dans le chapitre 8. Les ombres aideront aussi à varier les teintes.

Fait le même soir :

- **Les cailloux de 10 à 30 cm sont de vrais objets.** Les roues les sentent. Il y en a environ quinze fois plus qu'avant sur la piste, surtout là où le sol est dur, moins dans les ornières, et peu en forêt. Entre eux, le petit gravier reste une photo avec un effet de profondeur. Toujours aucun tonneau sur 42 essais.
- **Les teintes changent en roulant.** Pistes : ardoise, gris, ocre, terre rousse. Terre de forêt : noire, brune, rousse, grise. Sous les arbres : aiguilles brunes ou dorées, feuilles grises, mousse. Prés : trèfle, herbe, herbe sèche. Chaque arbre a son vert, et chaque coin de forêt aussi. Les pierres d'un chemin prennent la couleur de sa terre.
- **La route en béton** va du garage à Mayoux, puis jusqu'à Grimentz (5,3 km). Bouton « Essai : béton ». Des dalles de 5 m, chacune un peu bougée, des joints, des fissures, des bords rongés, et par endroits une dalle partie en gravier. Les nids-de-poule gardent l'eau après la pluie.
- **Le béton des villages** : une rue de 90 à 380 m dans la traversée de Vissoie, St-Luc, Ayer, Grimentz et Zinal, et un bout devant les hameaux (Mayoux, St-Jean, Pinsec, Mission). Chandolin aura le sien quand une piste y montera.

| Béton | Au village | À mi-chemin | Loin de tout |
|---|---|---|---|
| Surface partie en trous | moins de 1 % | 3 à 7 % | environ 15 % |
| Roulis et tangage à 40 km/h | 2°/s | | 8°/s |

La piste abîmée est à 19 à 25°/s : même vieux, le béton repose.

**Les flaques.** Chaque creux se remplit jusqu'au point le plus bas de son bord : à plat il garde une grande flaque, en pente l'eau s'en va. Rien n'est placé à la main, les ornières et les trous se remplissent tout seuls, et celles que les joueurs creusent aussi si le sol est assez plat.

| | Terre | Flaques |
|---|---|---|
| Il pleut | Trempée en 2 min 30 | Pleines en 3 min 30 : 7 % de la piste, 4 % de la forêt |
| La pluie s'arrête | Sèche en 15 min | Encore 60 % de leur eau après 15 min, sèches en 38 min. Les petites partent d'abord |

- Tant qu'il reste de l'eau, les ornières et les creux restent gras : on y glisse plus que sur le reste du chemin.
- Une roue qui entre dans une flaque éclabousse, s'entend, et freine à peine la jeep.
- Une nouvelle partie commence avec quelques flaques d'une pluie d'avant.
- L'eau est la même chez les deux joueurs, et dans la partie enregistrée.
- Le pierrier n'a pas de flaques : l'eau passe entre les pierres.

- L'état de chaque piste est un seul nombre dans le code (`World::RoughOf`), de 0 (roulante) à 2 (très cassante). Il suivra les niveaux.

### Poussière, boue et fumées

Fait le 30 décembre 2026, sur toute la carte. Les autres pistes restent lisses pour l'instant (choix de Lénaïc).

**Derrière les roues**, cela dépend du sol, de la vitesse, du patinage et de l'humidité :

| Sol | Sec | Mouillé |
|---|---|---|
| Piste en gravier | Poussière beige dès 10 km/h, épaisse à 40 ; gravillons | Brume d'eau, gravillons |
| Sentier de forêt | Un peu de poussière brun foncé, mottes si ça patine | Boue |
| Pré | Presque rien : l'herbe tient la terre. Mottes si ça patine | Boue |
| Rocher, pierrier | Un peu de poussière grise | Un peu de brume |
| Neige | Poudreuse et paquets de neige | Paquets de neige |
| Ruisseau | | Gerbe d'eau et brume |

- La pluie fait tomber la poussière tout de suite, avant même de mouiller la terre.
- À l'arrêt, le nuage rattrape la jeep et continue avec le vent. Au volant, rien n'entre dans la cabine.

**La fumée dit ce qui ne va pas.** Aucun pourcentage : la couleur suffit, comme sur une vraie voiture.

| Fumée | Ce qu'elle veut dire |
|---|---|
| Aucune | Moteur chaud et en bon état |
| Blanche et brève, au démarrage | Le moteur est froid, rien de grave |
| Noire, quand on accélère à fond trop bas dans les tours | Le moteur force : rétrograder |
| Noire même au ralenti | L'admission est bouchée |
| Bleue | Il brûle de l'huile : pistons ou bloc usés |
| Blanche, épaisse, qui dure | La culasse est usée |
| Vapeur au capot | Il surchauffe : s'arrêter et laisser refroidir |

- Le silencieux et le tuyau sont maintenant visibles sous la jeep. Sans échappement, la fumée sort sous le moteur.
- Réglage « Poussière et fumée » dans le panneau O, de 0 à 150 %.
- Chaque joueur calcule les effets chez lui, d'après la jeep qu'il voit : rien de plus à envoyer sur le réseau.
- Fluidité en 1440p, réaliste, jeep lancée : aucune perte mesurable (70 à 75 images par seconde, avec ou sans).

### La suspension

Ressorts et amortisseurs sont des pièces à trouver, montées roue par roue.

| Ressort | Raideur | Effet sur la hauteur |
|---|---|---|
| Souple | 24 000 N/m | −30 mm |
| D'origine | 30 000 N/m | référence |
| Ferme | 42 000 N/m | +34 mm |
| Rehaussé | 33 000 N/m | +71 mm |

Assouplie le 30 décembre 2026 : ressorts d'un cinquième, amortisseurs de presque la moitié, et 4 cm de course en plus. La caisse roule, plonge au freinage et se cabre à l'accélération.

Un ressort souple garde mieux les roues au sol, mais la caisse frotte plus vite. Un ressort rehaussé protège l'arbre, mais relève le centre de gravité.

### Usure et dégâts

**En conduite normale, rien ne s'use.** Les dégâts viennent d'un événement précis, que le joueur peut comprendre.

| Événement | Pièce touchée | Seuil de départ |
|---|---|---|
| Choc sec sur une roue | Pneu, puis crevaison | Dès 3 m/s, crevaison à 5,5 m/s sur rocher |
| Très gros choc | Amortisseur et ressort | Dès 4 m/s |
| Le dessous frotte au sol | Arbre de transmission | Appui de plus de 40 kg |
| Surchauffe | Culasse, et un peu les pistons | Au-dessus de 118 °C |
| Trop de pression de turbo | Pistons d'origine | Au-dessus de 13 bars dans le cylindre |

- Le sol compte : un choc dans la boue ne crève pas un pneu.
- Un pneu dégonflé accroche mieux, mais crève plus facilement.
- Un moteur en surchauffe s'abîme en plusieurs minutes : on a le temps de s'arrêter.

| Pièce abîmée | Conséquence |
|---|---|
| Arbre | Perte de puissance sur l'essieu. En 2e dans une côte de 8° : 66 km/h avec un arbre neuf, 58 km/h avec un arbre à 20 % |
| Bloc ou culasse | Perte de puissance, puis ne démarre plus |
| Piston | Ce cylindre perd de la force, le moteur tourne mal |
| Radiateur | Refroidit moins, donc surchauffe |
| Amortisseur | La jeep rebondit |
| Ressort | La caisse s'affaisse |

En gamme courte, un arbre abîmé se remarque peu, car il reste beaucoup de couple. Un bruit et une vibration préviennent le joueur.

### À ajouter : batterie, huile, essence, pneus et phares

Décidé le 30 décembre 2026, pas encore codé. Les tableaux marqués **[idée]** sont des propositions à valider.

**La batterie**

- Elle fait tourner le démarreur. Vide, le moteur ne démarre pas.
- L'alternateur la recharge en roulant. Elle se vide si on insiste sur un moteur noyé, ou si on laisse les phares allumés moteur coupé.
- Pour repartir : des câbles et une batterie de secours, ou lancer la jeep dans une descente en 2e. À deux, l'un pousse, l'autre lâche l'embrayage.
- C'est une pièce lourde, sous le capot, qui se démonte avec la boîte à outils.

**L'huile**

- Elle vieillit. Vieille, elle abîme davantage le moteur et lui enlève de la puissance.
- Plusieurs huiles existent, avec de meilleures performances. On les trouve ou on les rapporte au garage.
- **Elle vieillit très lentement.** Une vidange est donc rare, sauf si on veut mettre une huile différente.
- Elle vieillit surtout quand le moteur chauffe ou souffle fort, donc un gros turbo demande une bonne huile.
- Un choc sous la jeep peut faire une fuite. La jauge se lit capot ouvert.

| Huile **[idée]** | Effet | Contrepartie |
|---|---|---|
| Ordinaire | Référence | Vieillit plus vite à chaud |
| Épaisse | Protège un vieux moteur ou un gros turbo | Un peu moins de puissance |
| Performante | Plus de puissance, tient la chaleur | Rare |

**L'essence**

- La jeep a un réservoir, avec un niveau affiché. Vide, le moteur s'arrête.
- **Le réservoir est une pièce qu'on remplace**, jeep levée sur le pont, avec plusieurs volumes au choix.
- On peut emporter des jerricans. L'objet existe déjà (19 kg, 2 × 3 cases), mais il ne sert encore à rien. Il va dans le coffre, pas sur le toit : il est trop court.
- **Un porte-jerricans** est une pièce à trouver, montée à l'arrière, sur le coffre. On y accroche ensuite des jerricans, qui ne prennent plus de place dans la grille. **[idée]** Deux au maximum : pleins, ils pèsent 38 kg tout à l'arrière et allègent l'avant.
- Un long trajet oblige à choisir entre de l'essence et du butin. Le porte-jerricans rend ce choix moins dur, sans le supprimer.
- La consommation suit l'effort : un gros moteur, la gamme courte, la boue et les roues qui patinent coûtent plus cher.
- Un jerrican contient 20 litres. Il garde ce qui n'a pas été versé, et s'allège.
- L'essence pèse 0,75 kg par litre, comptée à l'arrière. L'essence qui reste dans l'ancien réservoir se récupère dans un jerrican.

| Réservoir **[idée]** | Poids du plein | Pour qui |
|---|---|---|
| 40 litres | 30 kg | Rester léger, partir près du garage |
| 60 litres, d'origine | 45 kg | Référence |
| 90 litres | 68 kg | Aller loin, mais plus bas à l'arrière : il frotte plus vite |

- **[idée]** On se ravitaille au garage. Une panne sèche n'est pas une punition : à deux, l'un garde la jeep, l'autre va chercher un jerrican.

**Les pneus**

- Plusieurs pneus et plusieurs largeurs. Aujourd'hui, il n'y a que deux roues : celle d'origine (20 cm de large) et celle à crampons (25 cm).
- La simulation tient déjà compte de la largeur : un pneu large s'enfonce moins. L'adhérence d'un pneu est encore la même sur tous les sols.
- Donner à chaque pneu une adhérence par sol, pour qu'aucun ne soit le meilleur partout.

| Pneu | Bon | Moins bon |
|---|---|---|
| Étroit | Boue peu profonde : il traverse et touche le dur | Sable |
| Large | Sable, boue profonde | Direction plus lourde, consomme de la puissance |
| À crampons | Terre grasse, boue | Rocher mouillé |
| À gomme tendre | Rocher | Boue, crève plus facilement |

**Les phares**

- Les ampoules et les phares se remplacent, avec plusieurs types au choix.
- On peut aussi monter des barres de phares sur le toit, pour mieux voir la nuit.
- **Fait le 30 décembre 2026** : la nuit, deux phares, les feux rouges, le feu de recul et la lueur des cadrans (touche F).
- Une barre de toit prend de la place prévue pour les planches et les bûches, et tire sur la batterie moteur coupé.
- Un choc de face peut casser une ampoule. Une ampoule de rechange tient dans une poche.
- Un projecteur orientable à la main : le passager éclaire pendant que l'autre conduit.

| Éclairage **[idée]** | Bon | Moins bon |
|---|---|---|
| Phares d'origine | Consomment peu | Éclairent près et jaune |
| Ampoules blanches | Voient plus loin | Chères à trouver |
| Phares longue portée | Loin et étroit, pour rouler vite | Rien sur les côtés |
| Barre de toit | Large et près, pour lire le terrain | Éblouit sous la pluie, prend le toit |

### À ajouter : treuil et snorkel

Demandé le 30 décembre 2026, pas encore codé. Ce sont des pièces à trouver, puis à monter soi-même.

**Le treuil**

- Il se monte **sur le pare-chocs avant**.
- On tire le câble à pied jusqu'à un arbre ou un rocher, on l'accroche, puis on enroule.
- **[idée]** Il est lourd et tout à l'avant : l'avant s'enfonce un peu plus dans la boue. Il vide vite la batterie, surtout moteur éteint.

**Le snorkel**, le tube qui remonte l'entrée d'air

- Il monte le long du pare-brise, **côté copilote**.
- Il permet de passer des gués plus profonds sans noyer le moteur.
- **[idée]** Il ne rend pas invincible : trop profond, la jeep flotte et le courant l'emporte. Il ne protège que l'air, pas la batterie.

### La carrosserie et la peinture

Faites le 31 décembre 2026.

- **La jeep ressemble à une Wrangler de 2010** à deux portes et toit dur : calandre à sept fentes, phares ronds, capot plat, ailes larges, charnières visibles, roue de secours sur la porte arrière. Sans logo ni marque. L'empattement, la voie et les roues n'ont pas changé, la conduite non plus.
- **Chaque pièce est séparée** : caisse, capot, portières, calandre, ailes, porte arrière, toit, pare-chocs, roue de secours. Elle pourra être remplacée par une neuve, sans rayure ni rouille.
- **Les portières et la porte arrière s'ouvrent** quand on monte et quand on fouille le coffre. L'autre joueur le voit aussi.
- **À l'atelier, P sort le pistolet à peinture.** La molette choisit parmi dix teintes, B passe de brillant à mat, E peint la pièce visée, T toute la voiture. Les rayures et la rouille restent visibles par-dessus.
- La couleur est enregistrée avec la partie, et la même chez les deux joueurs. La jeep d'une partie plus ancienne est vert foncé.
- Des places sont prévues pour la galerie, le treuil, le snorkel côté copilote, la rampe de phares et les jerricans. Rien n'y est monté pour l'instant : deux barres noires portent le chargement du toit.
- L'intérieur est simple : tableau de bord droit, compteurs, volant, leviers, frein à main, deux sièges et une banquette.

### À ajouter : pièces de carrosserie à trouver et galeries de toit

Demandé le 30 décembre 2026, pas encore codé.

**De la vieille jeep à la jeep neuve.** L'avant, le capot et les portières sont des pièces à trouver. On les remplace une par une, et la jeep change peu à peu d'aspect.

- Une portière de couleur différente reste visible : la jeep raconte ce qu'on a trouvé.
- **[idée]** Une vieille portière ferme mal : on entend plus le vent et la pluie. Un avant abîmé protège moins le radiateur.

**La galerie de toit** est aussi une pièce à trouver, avec plusieurs modèles.

| Modèle **[idée]** | Pour | Contre |
|---|---|---|
| Petite et légère | Garde le centre de gravité bas | Peu de place |
| Grande | Planches, bûches et pièces longues | Lourde et haute |
| Avec supports | Jerricans ou phares fixés à demeure | Moins de place pour le reste |

Sans galerie, une pièce longue ne se transporte pas : la petite galerie est donc l'une des premières choses utiles à trouver.

### À ajouter : la saleté et le lavage

Demandé par Lénaïc le 30 décembre 2026, pour plus tard.

- **La jeep se salit, et c'est précis** : la boue, la poussière et l'eau se déposent là où elles touchent vraiment la carrosserie, pas un voile égal partout.
- **Un carwash pour la laver.**
- **[idée]** Le jeu sait déjà ce que chaque roue soulève (boue, poussière, eau). Ces projections peuvent salir l'endroit touché : bas de caisse et ailes d'abord, arrière dans la poussière, capot après une grosse flaque.
- **[idée]** La boue sèche et s'éclaircit. La pluie et les passages dans l'eau en enlèvent une partie.
- **[idée]** Le carwash va dans les garages des villages. On passe le jet soi-même, et seule la zone visée devient propre.
- **[idée]** La même saleté chez les deux joueurs, et dans la partie enregistrée.

### À ajouter : l'intérieur de la jeep

Demandé le 30 décembre 2026, pas encore codé.

- **Le GPS** se trouve vers la fin du jeu. Avant, on se guide à la carte papier. Avec lui, plus besoin de la sortir : c'est une vraie récompense.
- **[idée]** D'autres pièces d'intérieur à trouver : tableau de bord, sièges, volant, boussole, radio, inclinomètre.
- **[idée]** Le GPS marche sur la batterie : contact coupé trop longtemps avec l'écran allumé, elle se vide.

### L'atelier

À l'atelier, on analyse la jeep. Chaque pièce apparaît en surbrillance avec un rectangle d'information :

```
┌──────────────────────────────────────┐
│ Arbre arrière                   60 % │
│ Usé                                  │
│ Puissance perdue sur cet essieu : 16 %│
└──────────────────────────────────────┘
```

**On ne voit que ce qu'on a sous les yeux.** Demandé le 30 décembre 2026 : tous les rectangles à la fois, c'est illisible.

- Le moteur : seulement capot ouvert, et dans le champ de vision.
- Les pièces du dessous : seulement si la jeep est levée.
- Les roues, la suspension et les freins : seulement ceux du côté où l'on se tient. Pas besoin d'enlever la roue pour lire l'état de la suspension et des freins.

Fait et vérifié le 30 décembre 2026, sauf pour **les freins : ils ne sont pas encore une pièce du jeu**. Il faudra les ajouter, un par roue, avec leur usure et leur effet sur le freinage.

Sur le terrain, pas de pourcentage : on devine la panne au bruit, à la fumée ou au comportement. L'atelier garde ainsi son intérêt.

### Quatre niveaux d'accès

| Niveau | Où | Matériel | Exemples |
|---|---|---|---|
| 1 | Partout | Cric | Roue |
| 2 | Partout | Boîte à outils | Turbo, admission, échappement, radiateur |
| 3 | Garage | **Pont élévateur**, on travaille dessous | Arbres, boîte de vitesses, ponts, suspension |
| 4 | Garage | **Chaîne et établi**, moteur sorti | Pistons, changement de bloc |

### Les gestes de l'atelier

- **Le pont élévateur** lève la jeep pour passer dessous. Il refuse de la reposer s'il manque une roue.
- **La chaîne** soulève le moteur par le haut, le fait traverser le garage et le pose sur l'établi. La jeep doit être au sol, le capot ouvert, et le radiateur et la boîte de vitesses démontés avant.
- **La chaîne sait aussi échanger deux moteurs.** Elle pose le bloc du coffre sur l'établi. Une fois ce moteur complet, elle sort l'ancien et met le nouveau à sa place.
- **Le cric** lève une seule roue, n'importe où. Il refuse une pente de plus de 10°. Dans la boue ou le sable, il faut une planche dessous.

### Changer de moteur, seul

Un bloc pèse de 110 à 175 kg, et on lève 40 kg à la main. Il faut un palan.

1. Prendre le **palan portable** (18 kg), posé devant le garage, et l'attacher sur le toit.
2. Reculer la jeep à moins de 6 m du bloc et appuyer sur E : le palan le charge dans le coffre. Il faut 9 x 6 cases libres pour le 6 cylindres.
3. Au garage, H pose le bloc sur l'établi.
4. Monter dessus les pistons, la culasse et l'admission.
5. Démonter le radiateur et la boîte de vitesses de la jeep, la reposer au sol, ouvrir le capot. H échange les deux moteurs.

L'écran de l'atelier dit à chaque étape ce que fera la chaîne et ce qui manque.

### Le principe : une pièce peut en bloquer une autre

Chaque pièce déclare ce qui la bloque et ce qu'il faut pour la démonter. Le jeu en déduit seul l'ordre de démontage :

```json
{
  "id": "vilebrequin_origine",
  "emplacement": "moteur.bas",
  "bloque_par": ["moteur_dans_chassis", "carter_huile", "volant_moteur"],
  "outils": ["boite_a_outils", "palan"],
  "lieu": "garage",
  "taille_grille": [4, 2],
  "masse_kg": 22,
  "usure": 0.35
}
```

Un turbo aura `"bloque_par": []` et `"lieu": "partout"` sur un moteur où il est accessible, et sera bloqué par d'autres pièces sur un moteur plus compact. Ajouter une pièce revient alors à ajouter des données, pas du code.

### Ce qui rend le montage agréable

- On démonte par **groupes de pièces**, pas boulon par boulon.
- **Chaque amélioration a une contrepartie.** Le turbo donne du couple, mais chauffe plus. Les gros pneus franchissent mieux, mais fatiguent la transmission.
- **Diagnostic à l'oreille et à l'œil** : un claquement, un sifflement ou la couleur de la fumée indique la panne (voir « Poussière, boue et fumées »).
- **Aucun geste ne se fait à deux obligatoirement.** Le palan se manœuvre seul.

### Crever

1. S'arrêter sur un sol assez plat et dur, sinon le cric s'enfonce.
2. Caler les roues, sinon la voiture peut rouler.
3. Desserrer les écrous **avant** de lever.
4. Lever, changer la roue, redescendre, resserrer.

Sans roue de secours, un kit de mèches permet une réparation provisoire. Une plaque placée sous le cric permet de lever sur sol mou.

## 8. Le monde

### Une seule carte, immense

Décidé le 30 décembre 2026. Pas de régions séparées, pas de chargement, pas de zone verrouillée : **tout se rejoint en roulant**.

**La règle du sommet : tout ce qu'on voit est un endroit réel.** En regardant en bas, on doit pouvoir se dire « on vient de là », montrer la vallée du doigt, et y retourner. Aucun décor peint.

**La carte est le val d'Anniviers, revisité.** Le relief et les couleurs viennent des vraies données suisses. Les pistes, les rivières, le barrage, la neige et la mer sont adaptés pour le jeu : ce n'est pas une copie.

- **18 × 23 km**, avec Zinal au centre. Du nord au sud : Vissoie et St-Luc, Grimentz, Zinal, puis les glaciers et les sommets de plus de 4 000 m.
- **Le départ est un simple garage dans Vissoie**, sur la vraie terrasse plate du vieux village, à 1 196 m. Fait le 30 décembre 2026. L'ancienne vallée inventée, avec sa rivière, sa boue et son sable, ne sert plus qu'aux essais.
- **C'est le terrain qui ferme la route, jamais le jeu.** On voit les sommets dès le début, et on peut essayer d'y aller tout de suite.
- **La mer entoure la région** et empêche d'aller plus loin, sans mur invisible.
- **La récompense des sommets** : le Cervin, la mer tout autour, et toute la vallée d'où l'on vient. Le Cervin est la seule montagne qu'on regarde sans pouvoir y aller.

**Les niveaux**

| Niveau | Où | Ce qui est difficile |
|---|---|---|
| 1 | Vissoie, le départ, et le village de Zinal | Peu de chose : terre, petits gués. Zinal est long, mais monte peu |
| 2 | Les hauteurs de Zinal (pistes de ski), St-Luc, Chandolin, et leurs hauteurs | La pente |
| 3 | Grimentz, et certains passages à Zinal, St-Luc, Chandolin et sur leurs hauteurs | Pente, rochers. Une raison de revenir mieux équipé |
| 4 | Le fond de Zinal et son glacier, le grand barrage, et certains passages à Grimentz | Neige, glace, altitude, distance |

Répartition revue le 30 décembre 2026. Les grands sommets (Bishorn, Weisshorn, Zinalrothorn) viennent tout à la fin, au-delà du niveau 4.

**Un glacier plus grand que le vrai** (demandé le 30 décembre 2026, pas encore fait) : le glacier ne suit pas la réalité d'aujourd'hui. Il descend bien plus bas dans la vallée, comme il y a peut-être 50 ans. Le but : une grande zone de neige et de glace à explorer.

**Un niveau est une indication, pas une serrure.** Aucun passage ne demande pile un équipement ou un angle. On peut contourner, se frayer un chemin, poser une planche. Quelqu'un de malin ou d'obstiné passe plus tôt que prévu.

**Les lieux forts**

- **Le grand barrage**, inspiré de Moiry : un mur de béton de 150 m, une route sur la crête, un lac, et un glacier au bout.
- **L'Hôtel Weisshorn**, au bout d'une route de gravier, avec toute la vallée en dessous.
- **Le lac du Toûno**, puis le sommet du Toûno à pied, plus tard, avec du matériel d'escalade.

**Des garages dans tous les villages**

- Le grand à **Vissoie** : pont, chaîne, établi pour le moteur.
- De petits à **Zinal, St-Luc et Grimentz** : essence, pneus, réparations simples.
- Pas encore codé : le jeu ne sait gérer qu'un seul garage pour l'instant, celui de Vissoie.

**Des villages fidèles aux photos satellites**

Pas deux ou trois chalets pour faire semblant : **chaque village a ses vrais bâtiments, à leur vraie place**.

- swisstopo publie chaque bâtiment en 3D avec la forme de son toit (swissBUILDINGS3D), libre d'usage avec mention de la source. Il faudra le télécharger, avec l'accord de Lénaïc.
- Les formes viennent des données, l'aspect du jeu : bois sombre, socle de pierre, volets.
- Villages prévus : Vissoie, St-Luc, Zinal, Grimentz, **Chandolin**, et les hameaux au bord des pistes.
- **Chandolin est à 2,3 km au nord du bord de la carte.** Il faudra l'agrandir d'environ 3 à 4 km, donc télécharger le relief et les photos en plus, refaire la carte et tracer une piste depuis St-Luc.

**Les alpages, seuls endroits où la partie s'enregistre**

- On n'enregistre pas n'importe où : il faut atteindre un alpage, ou revenir au garage, **aller au drapeau et appuyer sur E**. Partir loin est un vrai choix.
- Fait : 13 alpages au bord des pistes, de 1 270 à 2 700 m. Un chalet, un bassin et un **drapeau rouge et blanc** visible de loin.
- Roua, Toûno, Nava, Pralong, la Lé, Pinsec, Torrent, Châteaupré, Singline, Bendolla, Petit Mountet, Arpitettaz, Combautanna. Les noms sont du coin, les emplacements sont choisis pour le jeu.
- **[idée]** Plus tard : un lit pour passer la nuit, un fût d'essence, un établi simple.

**Ce qu'il y a aujourd'hui** : 23 pistes pour 92 km, tracées selon les niveaux ci-dessus, 13 alpages, 21 gués, 18 rivières, 33 lacs, et des forêts et des pierriers là où les photos aériennes en montrent. Les villages n'ont encore ni maisons ni garages.

**Ce qui coûte maintenant, c'est de remplir.** Avec quelque chose à voir ou à franchir toutes les deux ou trois minutes, 90 km de pistes demandent 130 à 200 endroits intéressants.

- **[idée]** Une trentaine de lieux faits à la main : granges, épaves, points de vue, refuges.
- **[idée]** Le reste est posé par le code selon le terrain, toujours aux mêmes endroits : troncs tombés, gués, éboulis, bourbiers, caisses.

**Donner une raison de tout parcourir**

- **[idée]** Un repère visible de loin dans chaque lieu : le barrage, une chapelle, un pont effondré, une antenne.
- **[idée]** Chaque lieu cache des pièces qui aident dans un autre. Les chaînes sont près du barrage, les pneus larges au bord du lac du Toûno.
- **[idée]** Pas de voyage rapide. La dépanneuse ramène au garage, rien n'emmène ailleurs. Les boutons « Envoyer la jeep à » du panneau servent seulement aux essais.
- **[idée]** Plusieurs chemins entre deux lieux, dont des raccourcis à ouvrir soi-même en dégageant un tronc ou en comblant un trou.

### Afficher le lointain sans ralentir

**Le principe : préparer une seule fois l'apparence des paysages lointains, et ne charger le détail qu'autour des joueurs.** La préparation se fait chez nous, avant de jouer, et le résultat est livré avec le jeu.

| Distance | Ce qu'on affiche aujourd'hui |
|---|---|
| Moins de 105 m | Le sol détaillé, avec les traces de pneus |
| Moins de 48 m | L'herbe et les fleurs, brin par brin |
| Moins de 110 m | Des sapins photographiés, avec leur ombre |
| Jusqu'à 1,3 km | Des sapins simplifiés |
| Jusqu'au bout | Le vrai relief, de moins en moins fin, avec les mêmes matières qu'au sol |

- **Ce n'est pas une photo**, mais un relief simplifié. La lumière, la nuit, la pluie et la brume le changent donc comme le reste, et il est juste sous tous les angles.
- Chaque PC affiche son propre décor. Rien de tout cela ne passe par le réseau, et deux joueurs peuvent être à deux bouts de la carte.
- **[idée]** Un passage ouvert par les joueurs s'ajoute à la version lointaine : on voit d'en haut la route qu'on a faite.
- La préparation se fait avec `Tools/make-world.sh`, en une vingtaine de secondes. Le résultat est dans `Monde`, environ 105 Mo.

### Une image réaliste

**Le style photoréaliste est choisi**, le 30 décembre 2026, face à un beau cartoon. Il est appliqué à toute la carte. Le cartoon reste disponible au lancement (`-OffroadStyle=cartoon`).

- **Les photos satellites ne sont plus collées au sol.** Elles disent seulement ce qu'il y a à chaque endroit : herbe, forêt, pierrier, roche, neige. Le jeu y pose ensuite ses propres matières.
- **Les sols, les rochers, les sapins et les herbes sont de vrais objets photographiés** de Poly Haven, en CC0, donc utilisables dans un jeu vendu.
- Le garage et les chalets ont du vrai bois, de la pierre et de l'ardoise.
- **Les cailloux ressortent** : l'image creuse la texture selon la hauteur de chaque pierre, avec son ombre. C'est une seule photo de 4 m de côté, posée par plaques de quelques mètres, chacune tournée et décalée au hasard : pas de motif qui se répète, et rien à refaire par endroit. Par-dessus, de vrais gravillons et de vraies pierres sont posés.
- **Reste à faire** : la jeep est encore faite de formes simples. La boue sur la caisse manque.

**Fluidité**, mesurée sur la RTX 3080 en 2560 × 1440, qualité maximale :

| Endroit | Images par seconde | Les 1 % les plus lentes |
|---|---|---|
| Forêt, à l'arrêt | 89 | 77 |
| Forêt, à 72 km/h | 75 | 62 |
| Pré, à 72 km/h | 81 | 70 |
| Piste abîmée, à 72 km/h | 77 | 62 |
| Sentier de forêt, à 72 km/h | 74 | 58 |
| Pierrier, à 72 km/h | 92 | 81 |

- L'herbe, les arbres et les cailloux n'entrent plus dans le calcul de la lumière indirecte : 6 ms gagnées par image.
- **Un plantage de la carte graphique au démarrage, corrigé** : environ un lancement sur six, vu seulement dans les essais sans fenêtre. Il vient d'Unreal 5.8.4 (calcul asynchrone, coupé dans `Config/DefaultEngine.ini`). Depuis : 0 sur 48. À réessayer à chaque mise à jour d'Unreal.
- **À prévoir** : des réglages de qualité pour les PC moins puissants.

### Les épaves

On ne trouve pas d'autres voitures à conduire, mais **des épaves à fouiller**, au fond d'une grange ou d'un ravin. Ce sont elles qui cachent les pièces.

- Démonter une pièce demande le même matériel qu'au garage : une grosse pièce oblige à revenir équipé.
- La jeep et les épaves sont fictives et inspirées d'une époque, pour éviter les licences de marques.

### Contemplation et météo

- **Les points de vue** : un banc, un cairn et une barrière en bois au bord du vide. Ils existaient dans l'ancienne vallée de départ, il faudra les poser à de vrais endroits.
- **Le ciel se couvre** en 14 secondes quand la pluie arrive : lumière grise, couleurs éteintes, montagnes noyées dans la brume. Il se dégage quand elle s'arrête.
- **La pluie change le terrain** : le gué monte et la piste devient boueuse. **[idée]** On peut camper et attendre que ça sèche : la pause devient un choix tactique.
- **Album photo** : les photos remplissent un carnet de voyage et débloquent des indices.
- **Jumelles et appareils photo** : des objets à trouver, de plusieurs qualités. Les meilleurs zooment plus loin. Les jumelles servent aussi à repérer un passage ou une épave.
- **Carte papier** : pas de GPS au début, il se trouve vers la fin du jeu. On note soi-même les passages et les trouvailles.
- **La jeep garde ses marques** : boue, rayures, bosses, autocollants des lieux visités.

### Les bisses et les vrais sentiers

Demandé le 30 décembre 2026, avec un schéma : le chemin, une bosse, le bisse, puis la montagne.

- **Un bisse** est un canal d'irrigation du Valais, creusé presque à plat dans la pente. Ceux du jeu sont à leur vrai emplacement : 40 km, dont neuf qui ont un nom (Lâcher-Roux, Saint-Jean, Saint-Luc, Vercorin, Avoin, Cuimey, Lourtier, Sorebois, la Tinda).
- **Sa forme** suit le schéma : le talus de la montagne, l'eau (90 cm de large, une trentaine de centimètres de fond), la bosse, puis le sentier là où il existe vraiment, sur 17 km.
- **Les sentiers** sont ceux de la carte suisse : 820 km, élargis de 1,5 à 2,4 m, soit à peu près la jeep (1,65 m d'un pneu à l'autre). En forêt ils sont en terre, avec des racines. Dans les raidillons, des pierres retiennent la terre en travers.
- Ils sont bordés de jeunes sapins : les branches des grands pendraient en travers.
- **Pas de bout de sentier inutile** (demandé le 30 décembre 2026). Un chemin peut partir d'un autre et s'arrêter dans la nature, mais pas après 20 mètres : il en faut au moins 60. Un morceau que rien ne relie à une route disparaît aussi. 320 bouts enlevés, 23 km. Les sentiers rejoignent maintenant le bord des routes. `Tools/PathPrep.cpp` fait ce tri, le recompte, et refuse d'écrire la carte s'il en reste un.
- **À faire : là où une route croise un bisse**, l'eau passe dessous dans un petit tunnel rond en béton. On voit l'entrée et la sortie de chaque côté, et la route continue par-dessus. Demandé le 30 décembre 2026, prévu juste après l'heure et les phares.
- **À faire : les rigoles en bois** des chemins de montagne. De temps en temps, une poutre avec une rainure est posée en travers de la route ou du sentier, presque droite (80 à 100 degrés), pour évacuer l'eau. Seulement pour les yeux et les roues : l'eau dedans n'est pas simulée. Demandé le 30 décembre 2026, à faire avec les tunnels.
- **Source à citer dans le jeu** : © swisstopo (swissTLM3D). Préparation avec `Tools/make-chemins.sh`, résultat dans `Monde/chemins.bin`.

### Une image plus belle qu'une photo

Demandé le 30 décembre 2026 : « il faut que ce soit comme une photo, mais même mieux, comme une photo photoshopée ».

Donc une image crédible, mais retouchée : lumière chaude et rasante, ombres douces et légèrement bleutées, lointains dans la brume, couleurs franches sans être criardes, et rien qui trahisse le jeu vidéo de près.

Ce qui est fait :

- **La lumière** : un soleil plus bas et plus chaud, l'ombre des nuages sur les pentes, de la brume entre les montagnes, et la lumière du sol qui éclaire le dessous des pierres et des branches.
- **La retouche** : contraste, couleurs, ombres un peu bleues et hautes lumières un peu chaudes, tout dans un seul fichier (`OffroadPicture.cpp`).
- **L'herbe** : des touffes plus petites et plus serrées, d'un vert moins criard. Au-delà de 20 à 40 m, le sol imite les touffes.
- **Les montagnes lointaines** : plus de motif répété sur les parois, mais des couloirs et des arêtes.
- **Les sapins** : chacun reste près de la vraie taille du modèle scanné, donc sans aiguilles géantes. Un jeune sapin garnit le pied des grands, et le pied s'enfonce dans les pentes.

**Les sapins, du plus détaillé au plus simple.** Ton idée : « 10 rendus de qualité de plus en plus simple, mais graduels, sinon on voit une délimitation ». Le principe est gardé, sans 10 modèles à stocker :

| Distance | Ce qui est dessiné | Comment ça change |
|---|---|---|
| Jusqu'à 40 à 60 m | Le vrai sapin scanné | Unreal retire des détails petit à petit, sans palier |
| Ensuite, jusqu'à 1 km environ | Son portrait, pris sous trois angles par le jeu | Chaque sapin bascule à sa propre distance, en fondu, avec la même teinte |
| Au-delà | La forêt peinte sur le relief | Chaque sapin s'efface aussi à sa propre distance |

Aucune ligne ne peut donc apparaître, puisque deux voisins ne changent presque jamais au même moment.

Fluidité en 1440p, réaliste, en roulant à 20 m/s : 73 images par seconde en forêt, 84 dans les prés, 75 sur le sentier. Avant ce chantier : 73, 79 et 73. Deux choses à savoir pour la suite :

- Unreal recalcule l'ombre de tout un groupe d'arbres dès que l'un d'eux change. Les sapins détaillés sont donc groupés par carré de 128 m, et changent par petits lots.
- La finesse des ombres est réglée dans `DefaultEngine.ini` : -0,5 au lieu de -1,5. Elles sont douces de toute façon.

Ce qui trahit encore le jeu vidéo : la jeep, faite de formes simples (point 5 de la feuille de route), et les nuages, un peu flous (chantier de la lumière).

### L'heure, la nuit et les phares

Demandé le 30 décembre 2026. Fait le même jour.

- **Le soleil suit sa vraie course** au-dessus du val d'Anniviers, début septembre : lever à 7 h à l'est, 50 degrés de haut à midi au sud, coucher à 20 h à l'ouest. Le rouge du soir vient de l'air lui-même, comme en vrai.
- **Une journée dure une petite heure** de jeu, dont une dizaine de minutes de nuit. Le matin et le soir, le temps passe deux fois moins vite qu'à midi : c'est là que la lumière est belle. Une partie neuve commence à 8 h 30, une ancienne partie aussi.
- **L'heure bleue** : pendant une vingtaine de minutes de l'horloge du jeu après le coucher, le ciel passe du rose au bleu profond, avec une bande orange là où le soleil est descendu. Les phares y sont plus doux qu'en pleine nuit : sinon, l'image se réglait sur eux et tout le reste devenait noir.
- **La nuit n'est jamais noire** : une lune presque pleine se lève quand le soleil se couche, avec les étoiles et la Voie lactée qui tournent autour de l'étoile polaire. On devine le chemin sans phares, mais on ne voit pas les pierres.
- **À deux, la même heure** : celle de l'hôte. Elle est enregistrée au drapeau avec le reste, et les phares aussi.
- **La jeep** (touche F) : deux phares dont on voit le faisceau dans la brume, des feux rouges plus forts au freinage, un feu blanc en marche arrière, la lueur des cadrans. L'autre joueur les voit.
- **À pied** (touche F) : la lampe de poche, si on l'a sur soi. Il y en a une dans le garage.
- **Les alpages** allument leurs fenêtres et la lampe de la porte : on les retrouve de loin dans la nuit.
- **Les sons** : la nuit, les oiseaux se taisent et l'ambiance du soir prend leur place.
- **L'herbe est éclairée comme la pente qui la porte** : avant, au soleil bas, les touffes faisaient des taches noires.
- **Pour essayer** (panneau O) : un curseur de minuit à minuit, quatre moments tout prêts, et le temps arrêté, normal ou rapide.

### Le prochain grand chantier : des paysages qui coupent le souffle

Retour du 30 décembre 2026, avec deux images trouvées sur internet (un rallye dans la neige, un chalet au bord d'un lac avec une cascade) : « il me manque un peu de wahoo, c'est un peu plat les décors, et au loin ça fait trop image GPS ». Pas besoin de les copier, il faut quelque chose de plus beau.

Ce que ces images ont, et pas nous :

| Ce qui fait la beauté | Chez nous aujourd'hui | À faire |
|---|---|---|
| **Des montagnes sculptées** : arêtes, couloirs, parois avec leur ombre | Au loin, le relief est lisse et colorié comme une carte vue du ciel | Ajouter du relief fin au loin (ravines, strates, éboulis), des parois en roche, une ombre franche dans chaque creux |
| **La neige** des sommets, posée sur les replats et absente des parois | Une couleur blanche presque plate | Neige selon la pente et l'altitude, qui brille au soleil et bleuit à l'ombre |
| **Une forêt en mur**, sombre et serrée, avec ses pointes sur le ciel | Des sapins clairsemés, de l'herbe dessous | Forêts bien plus denses au loin et sur les pentes, lisières serrées, sous-bois sombre |
| **Des plans séparés** : chaque crête plus claire que la précédente | Tout a presque la même force | Brume d'altitude réglée par distance, nappes de brume au fond des vallées et sur l'eau |
| **Un soleil bas, presque de face** | Souvent un soleil haut ou dans le dos | Des matins et des soirs plus longs, liseré de lumière sur les arbres et la jeep |
| **Un premier plan vivant** : hautes herbes, fleurs, reflets, lampes allumées | De l'herbe courte et régulière | Touffes hautes, fleurs par plaques, bord d'eau, fenêtres allumées |
| **Le mouvement** : traces, neige soulevée, flou au ras du sol | Poussière seulement | Flou de vitesse léger, plus de matière soulevée |

L'ordre proposé : le lointain d'abord (relief, neige, forêts, brume), puis l'eau, puis le premier plan.

**Des arbres vraiment différents** (demandé le 30 décembre 2026) : « est-ce que c'est tout le temps les mêmes arbres ? Il faudrait en dessiner plusieurs, pour avoir un peu de variation autre que la taille ». Aujourd'hui, six modèles seulement, tous des sapins : trois grands et trois jeunes. Le reste ne change que par la taille, l'orientation et la teinte.

**Trois photos de la vraie vallée servent de modèle** (données le 30 décembre 2026, rangées dans `Monde/Source/references/`, hors de git) :

| Photo | Ce qu'on y voit | Ce que ça change chez nous |
|---|---|---|
| **Le torrent des Moulins** | L'eau est presque toute blanche dans la pente. Elle n'est bleu-vert très clair que dans les bandes plus calmes | Écume selon la pente, plus de brun |
| | Elle descend par marches, et des rochers sombres, mouillés et moussus la coupent en deux | Petites chutes à chaque marche, l'eau contourne les blocs |
| | Des troncs morts couchés le long du lit, une souche arrachée avec ses racines | Bois mort dans les torrents |
| | Une vapeur blanche au pied de la chute | La brume d'eau, comme la brume des vallées |
| | Les deux rives sont couvertes de grandes feuilles, de fougères et de petites fleurs bleues | Une végétation de bord d'eau, sans terre nue |
| **Le lac de Moiry** | Un turquoise laiteux, presque lumineux. Le vent dessine de longues rides par plaques, et entre elles les montagnes se reflètent | La couleur et le vent des lacs de glacier |
| **Le chemin depuis le funiculaire de Saint-Luc**, assez en altitude | Un gravier clair, gris-beige, bien tassé. Les pierres plates sont prises dans le sol et ne dépassent presque pas | Des pierres claires à ras du sol en plus des petits cailloux |
| | Du gravier fin sur les bords, puis l'herbe tout de suite | Bords de piste plus nets |
| | Des mélèzes vert tendre, aux branches souples jusqu'au sol, et des aroles plus sombres, en groupes serrés | Les espèces d'altitude, serrées, avec leurs branches basses |
| | Des troncs courbés à la base, dans la pente | Des troncs tordus par la neige |
| | Buissons, hautes herbes, fleurs jaunes et roses au bord, un petit torrent blanc juste à côté | Un bord de chemin bien plus fourni |

- **[à faire] Plusieurs silhouettes par espèce** : fin et élancé, large et touffu, penché par la neige, cime cassée, un côté sans branches.
- **[à faire] Plusieurs espèces, chacune à sa place**, comme dans la vraie vallée : des sapins et des feuillus en bas, des mélèzes dans les pentes au soleil (ils jaunissent en automne), des aroles trapus près de la limite des arbres.
- **[à faire] L'altitude change l'espèce et la taille** (« selon l'altitude c'est pas les mêmes et les mêmes tailles »). Le passage d'un étage à l'autre se fait en mélange, jamais par une ligne :

| Altitude, à peu près | Arbres | Taille et densité |
|---|---|---|
| Moins de 1200 m, autour de Vissoie et plus bas | Sapins, pins et feuillus (bouleaux, frênes) | Grands, 20 à 30 m, lisières touffues |
| 1200 à 1700 m | Surtout des sapins serrés, quelques mélèzes | Les plus grands, forêt sombre en mur |
| 1700 à 2100 m | Mélèzes, premiers aroles | 12 à 20 m, plus clairs, de l'herbe dessous |
| 2100 à 2300 m, la limite de la forêt | Aroles trapus, mélèzes tordus par le vent | 3 à 10 m, isolés ou par petits groupes |
| Plus haut | Buissons bas : genévriers, rhododendrons | Moins d'un mètre, puis plus rien |

- **[à faire] Des arbres morts** : troncs gris debout, chablis couchés, souches, branches au sol.
- Chaque nouveau modèle a besoin de son portrait pour le lointain (`Tools/make-sapins.sh`), et la forêt vue de loin doit garder la même teinte.

**La brume** (commencée le 30 décembre 2026) :

- **Des nappes au fond des vallées et sur les lacs**, à l'aube. Le soleil les fait disparaître vers 11 h, et elles reviennent doucement la nuit. Un jour sec, il n'y en a pas à midi.
- **Un voile léger** qui remplit la vallée à ces heures-là : les pentes s'éclaircissent avec la distance, et les sommets en sortent nets.
- **La forêt qui fume après la pluie** : des mèches entre les sapins, plus fortes juste après l'averse que pendant.
- **Des bancs de brouillard sur la grande eau** en bas de la vallée, avec des trous.
- **La lumière passe dedans** : dorée face au soleil, bleue dans l'ombre d'une montagne, grise sous la pluie.
- **Les deux joueurs voient la même** : elle dépend de l'heure et de l'eau dans le sol, déjà partagées.
- **Le soleil au ras de l'horizon est rose doré**, plus rouge sang.
- Seulement dans le style réaliste pour l'instant.
- Quand il n'y a pas de brume, le jeu ne la calcule pas du tout. Son coût au matin reste à mesurer en images par seconde (`-OffroadSansBrume` pour comparer).
- La partie d'essai `brume` vérifie ses heures ; avec des images, elle montre dix paysages de l'aube à la nuit.

### À ajouter : la suite de la lumière, et l'eau

Demandé le 30 décembre 2026, juste après la route en béton, les cailloux et les teintes.

1. **L'heure, la nuit, les phares** : fait, voir ci-dessus.
2. **Le ciel et l'air** : des nuages à une vraie altitude, pour pouvoir passer **au-dessus** depuis les sommets.
3. **Les particules** : poussière, boue et fumées calculées par la carte graphique, donc plus nombreuses, et éclairées par les phares.
4. **L'eau** : de beaux cours d'eau de toutes tailles, du ruisseau au torrent, et des chutes d'eau.

**L'eau vive** (commencée le 30 décembre 2026, d'après la photo du torrent des Moulins et celle du lac de Moiry) :

- **Le lit va de bassin en petite chute** dès que ça descend. La carte compte 2 255 chutes de plus de 75 cm, la plus haute fait 2,9 m. Une chute n'est jamais droite : elle avance ici et recule là.
- **Tous les cours d'eau n'écument pas** (demandé le même jour). Le blanc reste aux chutes et aux passages raides : 13 % de l'eau est blanche, 55 % presque lisse. Entre les filets blancs, on voit toujours l'eau claire et le lit.
- **L'eau bouge** : l'écume et les rides descendent avec le courant, plus vite au milieu et dans la pente.
- **Des blocs mouillés** dans le lit et sur les rives, plus gros quand c'est raide, et des petites pierres serrées au bord. Les gros blocs arrêtent la jeep.
- **Du bois mort** en travers, là où une forêt est proche : des troncs cassés, et parfois une souche avec ses racines. Ils arrêtent aussi la jeep.
- **Les 21 gués restent libres** : ni bloc ni tronc, eau calme, 62 cm au plus.
- **Une vapeur** au pied des chutes proches, et un torrent blanc s'entend de plus loin.
- **De loin**, le fil de l'eau est peint sur la montagne : blanc dans les pentes, sombre à plat.
- **Les lacs** : le turquoise laiteux est réservé au lac de Moiry (décidé le même jour). Tous les autres, et toutes les rivières, ont une eau claire, sombre en profondeur, et on voit les pierres du bord. Le vent ride l'eau par plaques, avec un miroir entre elles, sans motif qui se répète.
- **Les lacs ne débordent plus par carrés** : là où le bord était plus bas que l'eau, une petite digue de terre la retient. Seul Moiry n'est pas touché, son barrage est un chantier à part.

**L'eau, ce qui reste à faire** :

- Le vrai torrent des Moulins et les autres petits torrents qui ont un nom (Nava, Pinsec, Barneuza, Tracuit...) ne sont pas encore sur la carte : elle ne garde que les 18 plus gros cours d'eau.
- Des fougères et de grandes feuilles au bord de l'eau.
- **Le barrage de Moiry** (capture du même jour) : des pointes de roche en dents de scie traversent le mur de béton. Le relief de la carte contient déjà la bosse du vrai barrage, en grille trop grossière, et elle dépasse du mur dessiné par-dessus. Il faut creuser le terrain derrière le béton, et faire un vrai raccord avec la montagne sur les côtés.
  - **Côté lac**, une plage de cailloux en dents de scie sépare l'eau du mur. En vrai, il n'y a pas de terre : l'eau du lac vient directement contre le béton.
  - Sur la crête, des plaques de gravier apparaissent à travers la route en béton.
  - Même cause partout : le relief est stocké tous les 4 m, trop grossier pour une paroi aussi raide (`BuildDam` dans `Tools/WorldPrep.cpp`).

Les techniques citées, et où on en est :

| Technique | À quoi elle sert | Aujourd'hui |
|---|---|---|
| Géométrie procédurale | Sol, ornières et cailloux créés par le code | Fait |
| Textures PBR | Des matières qui réagissent juste à la lumière | Fait, sauf la jeep |
| Diffusion atmosphérique | Le bleu du ciel, le rouge du soir | Fait, à toute heure |
| Nuages en volume | Des nuages qu'on traverse et qu'on dépasse | En place, altitude à régler |
| Particules sur la carte graphique | Beaucoup plus de poussière et d'embruns | À faire |
| Flou de mouvement, bien réglé | La sensation de vitesse | À faire, coupé pour l'instant |
| Feuillage découpé | Des aiguilles et des brins d'herbe fins | Fait |
| Ombres douces | Des ombres floues avec la distance | Fait, réglées avec l'image |
| Diffusion sous la surface | Les feuilles laissent passer le soleil. La neige aussi, plus tard | Fait pour le feuillage |
| Reflets planaires | Un lac comme un miroir | À essayer, très cher : la scène est dessinée deux fois |
| Pentes animées | Les rides de l'eau | Fait pour les flaques, les rivières et les lacs |
| Brouillard en volume | Les rayons de lumière et les faisceaux des phares | Fait : brume entre les montagnes, faisceaux des phares |
| Émission et halo | Phares, feux arrière, voyants, soleil rasant | Fait |

La fluidité se mesure à chaque ajout : on garde ce qui se voit, on jette ce qui coûte sans se voir.

### Les animaux

Des animaux de la région. Pas encore codé.

- **Les marmottes** se cachent dans leur terrier au bruit du moteur, puis ressortent quand c'est redevenu calme. Moteur coupé et sans courir, on peut les approcher.
- **Chamois et bouquetins** dans les rochers, en altitude.
- **Vaches d'Hérens** dans les alpages.
- **[idée]** Les photographier remplit une page de l'album. C'est une bonne raison de s'arrêter, et de trouver un meilleur appareil.

### Pour bien plus tard : grimper à pied

Au bout de la piste, le sommet se finit à pied : on grimpe, on profite de la vue, puis on redescend en rappel. Il faut avoir son matériel **sur soi, dans le sac**.

- Corde, baudrier, descendeur et mousquetons prennent de la place : il faut choisir ce qu'on emporte.
- À plusieurs, on se partage le matériel, et l'un assure l'autre. Seul, on s'assure soi-même.
- Le sac gêne en paroi : on peut le laisser en bas ou le hisser avec la corde.
- Depuis le sommet, on repère et on note sur la carte des lieux invisibles d'en bas.

### Les sons

**Des enregistrements libres d'abord, le calcul pour le reste.**

- 23 sons enregistrés en licence CC0, donc utilisables dans un jeu vendu. La liste est dans `Sons/A-TELECHARGER.md`. `Tools/prepare-sounds.sh` les découpe et range le résultat dans `Sons/Prets`, que le jeu lit au lancement.
- Le calcul sert à ce qu'un enregistrement ne sait pas faire : suivre le régime exact, le nombre de cylindres, un piston mort, le turbo, les pignons. S'il manque un fichier, tout redevient calculé.

**Ne jamais se répéter bêtement.**

- Chaque petit bruit a plusieurs prises (14 pas sur le gravier, 7 fermetures de portière…). Le jeu en tire une au hasard, jamais une des trois dernières, et change un peu la hauteur et le volume.
- Le moteur change d'extrait plusieurs fois par seconde, parmi les passages enregistrés au même régime.
- Pluie, rivière et vent démarrent ailleurs à chaque partie, et leur vitesse dérive très lentement.

**Ce qu'on entend**

| Quoi | Selon |
|---|---|
| Moteur | Régime, gaz, cylindres, usure, turbo. Étouffé en cabine et avec la distance |
| Roues | Gravier, terre, roche, boue, eau ; vitesse et patinage |
| Pluie | Dehors, ou sur le toit quand on est à l'abri |
| Rivière | Distance, côté, crue |
| Oiseaux, vent | Les oiseaux se taisent sous la pluie, le vent forcit en hauteur |
| Pas | Sol sous les pieds, allure |
| Gestes | Portière, capot, levier, frein à main, clé, chaîne, palan, objet posé, chocs, plouf |

**Régler les volumes en jouant.** La touche O ouvre un panneau à droite, à pied comme au volant.

- Un curseur par son, de 0 à 400 %. Le milieu, 100 %, est le volume d'origine.
- Un point vert montre les sons qui jouent en ce moment.
- « seul » fait écouter un son sans les autres pendant 4 secondes.
- Chaque réglage s'enregistre tout seul dans `Reglages/sons.txt`, une ligne par son : `roues_boue = 150`. Le jeu relit ce fichier au lancement.
- Le panneau sert aussi à faire pleuvoir, à choisir l'heure, à envoyer la jeep dans un lieu et à voler.
- La **sensibilité du volant** au clavier s'y règle aussi, de 25 à 200 %. Elle est gardée dans `Reglages/confort.txt`, chacun a la sienne.

**Le contact.** Monter dans la jeep lance le démarreur, descendre coupe le moteur. Un moteur noyé toussote avant de repartir.

À faire le jour où on empaquette le jeu : y inclure le dossier `Sons/Prets`.

## 9. Ce qui existe déjà

État relevé le 29 décembre 2026.

| Jeu | État | Points communs | Ce qu'il n'annonce pas |
|---|---|---|---|
| **over the hill** | Sorti le 14 octobre 2026, environ 95 % d'avis positifs | Offroad calme, 1 à 4 joueurs, treuil, plaques, améliorations à trouver | Démontage du moteur, coffre quadrillé, guidage à pied |
| **Off-Road With Your Friends** | Prévu le 1er février 2027 | Jusqu'à 8 joueurs, à pied, treuil, crevaison, pression, voix de proximité | Pièces à trouver, coffre quadrillé, démontage |
| **Hold My Winch!** | Prévu en 2027 | Coop, treuils, à pied | Pièces, coffre quadrillé, démontage |
| **Car Mechanic Simulator 2027** | Prévu au 1er trimestre 2027 | Moteur modulaire, coop | Offroad, exploration |

**Ce que j'en conclus :**

- Le public existe : `over the hill` a dépassé le million de listes de souhaits avant sa sortie.
- L'offroad coop tranquille ne suffit plus à se démarquer.
- Des critiques reprochent à `over the hill` une progression surtout cosmétique et peu de récompense. C'est justement le point fort de ce projet.
- **La combinaison à défendre : guidage à pied + coffre limité + vraie mécanique.** Aucun des jeux consultés n'annonce les trois.
- **Une seule carte est une vraie différence.** `over the hill` est découpé : trois cartes au Canada et deux en Algérie, d'après TechRadar.
- **Attention au vide.** La même critique trouve ses paysages beaux mais pauvres en choses à faire. Une plus grande carte aggrave ce risque si elle n'est pas remplie.

## 10. Technique

### Moteur : Unreal Engine 5.8 (décidé le 29 décembre 2026)

Organisation du travail : la logique et la physique en C++, les réglages et les visuels dans l'éditeur. La comparaison qui a mené à ce choix :

| | Unreal 5 | Godot 4 | Unity |
|---|---|---|---|
| Lumière et paysages | Le plus fort sans effort | Demande plus de travail | Bon, avec du réglage |
| Grands terrains | Intégré | Via extension | Intégré, plus ancien |
| Sol déformable | Extension existante (TerraMech) | À écrire | À écrire ou acheter |
| Prise en main | Difficile, C++ et Blueprints | La plus simple | Moyenne |
| Travail avec Claude Code | Bon en C++, limité sur les Blueprints (fichiers binaires) | Très bon, tout est en texte | Bon en C# |

Unreal l'emporte parce que la lumière et le paysage sont un pilier du jeu. Godot aurait été plus simple pour un premier jeu, avec un style moins ambitieux.

Version conseillée : la 5.8. TerraMech annonce la 5.7 et la 5.8, sous Windows uniquement. Une 5.9 semble sortie en décembre 2026, à éviter tant que les extensions ne suivent pas.

Le PC actuel (RTX 3080, Ryzen 5 7600X, 32 Go) convient au développement sous Unreal.

Outils nécessaires :

- **Visual Studio 2026** avec le compilateur **MSVC 14.50**. Epic indique que la version 14.51 n'est pas prise en charge par Unreal 5.8.
- **SDK Windows 10.0.26100**
- **Un chemin de projet sans accent** : des utilisateurs signalent des erreurs de compilation quand le chemin en contient.

### Organisation du code

- `Source/OffroadSim` : les règles du jeu et la physique de la jeep, en C++ pur, sans Unreal. Tous les réglages sont dans `Private/JeepTuning.h`.
- `Source/Offroad` : la partie Unreal, qui mesure le terrain, applique les forces et affiche.
- `Tests/run-tests.ps1` : compile et vérifie la simulation en quelques secondes, sans ouvrir Unreal.
- `Tests/build-unreal.sh` : compile le projet dans Unreal.
- `Tools/make-materials.sh` : refabrique les matériaux du sol, de l'eau, du lointain, des arbres, du béton et de la pluie.
- `Tools/make-world.sh` : refait la grande carte à partir des données suisses. `Tools/download-relief.sh` retélécharge ces données, 414 morceaux de relief et autant de photos.
- `Tools/prepare-sounds.sh` : découpe les enregistrements et repère chaque cycle du moteur.
- `Tests/run-sounds.ps1` : vérifie les sons sans rien jouer (volumes, répétitions, coût), et les écrit dans `Saved/Sons`.
- `Jouer.cmd` : lance le jeu sans ouvrir l'éditeur.
- `Tools/pour-un-ami.ps1` : prépare le paquet à envoyer à un ami, dans `Envois`.
- `Source/Offroad/OffroadBodywork*` et `OffroadSheet*` : la carrosserie, dessinée par le code comme de la tôle pliée. `Tools/dessine-jeep.sh` en fait des images avec le processeur seul, sans carte graphique.
- `Tests/copy-build.sh` : compile et essaie une copie, sans toucher à la version jouable.
- `Tools/make-styles.sh` et `Tools/make-decor.sh` : refabriquent les matières des deux styles et les objets photographiés. `Tools/download-scans.sh` retélécharge ceux-ci. `Tools/make-sapins.sh` refait les portraits des sapins, à relancer seulement si leurs modèles changent.
- `Tests/play-test.ps1` : le jeu joue tout seul, partie par partie, et vérifie chaque étape. La conduite se mesure sur un **terrain d'essai** (`-OffroadTerrainEssai`), l'ancienne vallée de départ, toujours la même. La partie `depart` vérifie le garage de Vissoie et que le lointain est peint pour la bonne position de carte, `piste` mesure la vie de la conduite sur piste lisse, piste abîmée et pré, `sentiers` fait de même sur le sentier de forêt et dans le pierrier, `style` compare les images, et `-Uncapped` mesure la fluidité. Sans carte graphique par défaut, avec `-Images` pour des captures d'écran. Trois parties à la fois, deux si un jeu tourne. La partie `son` calcule le son en restant muette, la partie `reglages` se joue toujours avec image, sur la puce du processeur. `-Images -Adapter 1` prend les captures sur la puce graphique du processeur et laisse la carte libre.

### La grande carte

Faite le 30 décembre 2026.

| Quoi | Comment |
|---|---|
| Relief | Un point tous les 4 m sur 18 × 23 km, plus de petits détails calculés. Lu en 0,2 s au lancement |
| Sol où l'on roule | Des carrés de 32 m, un point par mètre, calculés en arrière-plan autour des joueurs et de la jeep |
| Pistes | Tracées par un calcul qui cherche le chemin le moins pénible, avec de vrais lacets |
| Rivières | Calculées depuis le relief, là où l'eau s'écoulerait |
| Pourtour et Cervin | Inventés par calcul. Le vrai relief du Cervin demanderait un téléchargement de plus |

**Reste à faire**

- Celui qui arrive reçoit tout le sol déjà creusé, environ 2 à 3 Mo par kilomètre de piste neuve (calculé, pas mesuré). Il faudra envoyer d'abord ce qui est près de lui.
- Les jeux comparent leur sol entier toutes les 5 secondes. Après des heures de route, il faudra comparer morceau par morceau.

Les données viennent de swisstopo et sont libres d'usage. La source doit être citée : « © swisstopo » est affiché dans le panneau O.

### La sauvegarde

Faite le 30 décembre 2026.

- **Quand** : seulement au drapeau d'un alpage ou du garage, avec la touche E.
- **Quitter sans enregistrer** fait reprendre au dernier drapeau. Le panneau O dit lequel, depuis quand, et où est le plus proche.
- **Quoi** : la jeep et ses pièces, l'usure, la couleur de chaque pièce de carrosserie, le coffre et le toit, tous les objets, l'établi, le pont et le cric, chaque trace dans le sol, l'eau et la pluie, le sac et la place du joueur.
- **À deux**, seule la partie de l'hôte s'enregistre. Ce que portait l'ami se retrouve par terre, là où il était. Celui qui rejoint un ami reprend ensuite sa partie à lui, à son dernier drapeau.
- **Les parties commencées dans l'ancienne vallée continuent** : le garage garde ses affaires, ce qui traînait dans la vallée est rangé dans la cour ou à sa nouvelle place, et l'arbre de transmission est déjà monté sur la jeep.
- **Où** : `Partie/partie.sav`. L'enregistrement d'avant reste dans `partie-avant.sav` et sert tout seul si le premier est abîmé.
- « Recommencer à zéro », dans le panneau, demande deux clics et garde l'ancienne partie sous le nom `partie-du-….sav`. Pour la reprendre, la renommer `partie.sav`.
- **Règle pour la suite** : une nouveauté se range dans un nouveau morceau du fichier. Un essai relit une vraie partie de la première version, gardée dans `Tests/Parties`, pour qu'aucune mise à jour ne fasse perdre une partie.

| Mesure | Valeur |
|---|---|
| Pire arrêt du jeu pendant l'enregistrement | moins de 1 ms par image, sur une petite partie |
| Poids | 150 ko après un essai, environ 0,6 Mo par km de vieille piste avant compression (calculé) |

### Multijoueur

**Principe retenu, essayé le 29 décembre 2026 avec deux jeux reliés sur le même PC :**

- **Une seule machine calcule la jeep et le sol** : celle du conducteur. Il conduit donc sans attendre le réseau. En coop, la triche n'est pas un enjeu.
- Elle envoie la position de la jeep 30 fois par seconde. Les autres la montrent avec un petit retard, pour rester fluides quand des paquets se perdent.
- Pour le sol, elle envoie la **liste des gestes** (chaque passage de roue, chaque instant où la boue coule), pas le terrain. Les autres rejouent la même liste, au moment où la jeep montrée passe. Un pas dans la boue est demandé à celui qui conduit.
- **Le volant change de main** : l'état complet de la jeep suit (pièces, usure, coffre, moteur, roues). Si le conducteur quitte la partie, l'hôte reprend la jeep là où elle est.
- Un joueur qui arrive reçoit tout le sol déjà creusé. Toutes les 5 secondes, les jeux comparent leur sol entier. S'il différait, il serait renvoyé.
- L'hôte sert de relais et décide de la météo. L'hébergement se fait par un joueur, sans serveur à payer.
- **Le volant commande tout** : l'hôte distribue les places, et la machine de celui qui conduit devient celle qui calcule. Sans conducteur, c'est l'hôte.
- **Une action sur ce qui est commun part chez celui qui a la main.** Il la fait une seule fois, dans l'ordre d'arrivée, puis répond avec ce que le joueur porte maintenant. Rien ne peut être pris deux fois.
- Chaque joueur décide de sa propre position. Debout sur la jeep, il est placé par rapport à elle, donc au bon endroit chez les autres.

**Jouer à deux, aujourd'hui :**

- Touche O, « Ouvrir ma partie » : la partie en cours continue et devient ouverte. Le panneau affiche l'adresse à donner.
- L'ami tape cette adresse, puis « Rejoindre ». Il arrive à côté de l'hôte. Il quitte sa partie à lui et la reprendra à son dernier alpage ; si personne ne répond en 20 secondes, il y reste.
- Portière gauche : conduire. Portière droite : passager. Une place prise est refusée.
- On voit l'autre marcher, s'asseoir, tourner la tête et le volant. Son nom est affiché, avec la distance quand il est loin.
- On entend ses pas et les bruits de la jeep qu'il conduit.
- **Tout est commun** : objets au sol, coffre, toit, pièces, établi, pont, cric, chaîne et capot. On peut fouiller le coffre pendant que l'autre est au volant.
- Si deux joueurs prennent le même objet au même instant, un seul l'obtient. L'autre lit « Trop tard ».
- On voit ce que l'autre porte. S'il quitte la partie, ce qu'il avait sur lui reste par terre, là où il était.
- Quelqu'un dans la jeep bloque le pont, le cric et la chaîne. Quelqu'un au volant bloque le capot.
- Si l'hôte ferme, l'invité revient dans sa propre partie. Si l'invité part en conduisant, l'hôte récupère la jeep.
- Dans la même maison, l'adresse suffit, et Windows peut demander une autorisation au premier essai. Par internet, le plus simple est **Tailscale** sur les deux PC : le panneau affiche aussi cette adresse, qui commence par 100. Sans lui, il faut l'adresse publique de la box et le port 7777 en UDP ouvert vers le PC de l'hôte.

| Mesure | Connexion parfaite | 75 ms dans chaque sens, 5 % de paquets perdus |
|---|---|---|
| Écart moyen de la jeep montrée | moins de 0,3 cm | 0,3 cm |
| Pire écart | 2 cm | 3 cm |
| Sol | identique au bit près | identique au bit près |
| Prendre le volant | 0,1 s | 0,3 à 0,5 s |
| Débit | moins de 10 ko/s | moins de 10 ko/s |

Reste à vérifier : deux vrais PC, avec des processeurs différents, à travers internet. L'ami installe Unreal Engine 5.8, puis reçoit le paquet fait par `Tools/pour-un-ami.ps1` (118 Mo, déjà compilé, carte comprise). Il le décompresse et double-clique sur `Jouer.cmd`. Le paquet est à refaire et à renvoyer après chaque changement : il faut la même version et la même carte des deux côtés. Le jeu prévient si les cartes sont différentes.

**La suite, dans cet ordre :**

1. **Se voir** : fait le 29 décembre 2026.
2. **Partager** : fait le 29 décembre 2026.
3. **Guider** : sonder, baliser, treuiller. Pas de gestes, on se parle en vocal.

Essais : `Tests/two-test.ps1` relie deux jeux sur ce PC et les fait jouer au clavier (`-Lag 75 -Jitter 30 -Loss 5` pour une mauvaise connexion, `-Leave` pour un conducteur qui quitte la partie, `-Close` pour un hôte qui la ferme, `-Things` pour les objets et l'atelier, `-Far` pour jouer près du glacier de Zinal, à 15 km du garage, `-Images invite` pour des captures). Pour essayer soi-même, seul : `Tools/deux-fenetres.ps1`.

## 11. Feuille de route

Chaque étape répond à une question. Si la réponse est non, on corrige avant de continuer.

| Étape | Contenu | Question à valider |
|---|---|---|
| **0. Base** | Moteur, projet vide, Git avec LFS | Le projet se lance-t-il sur deux PC ? |
| **1. Conduite** | La jeep en cubes, un terrain gris, boue et rocher | Est-ce amusant 10 minutes sans objectif ? |
| **2. Guidage** | 2 joueurs en ligne, vue intérieure, guide à pied, balises, treuil | Descendre guider change-t-il vraiment la réussite ? |
| **3. Coffre** | Grille, poids, crevaison complète | Hésite-t-on devant un coffre plein ? |
| **4. Garage** | 15 à 20 pièces, blocages, palan | Sortir un moteur est-il satisfaisant ? |
| **5. Tranche complète** | La grande carte, Vissoie fini et réaliste, une épave à fouiller | Des inconnus veulent-ils y rejouer ? |
| **6. Production** | Finir les autres lieux un par un, page Steam et démo | |

Les étapes 1 à 4 se font **sans graphismes**. Le multijoueur arrive dès l'étape 2, car l'ajouter plus tard obligerait à réécrire la physique et l'inventaire.

### Ce qui reste à coder, dans l'ordre proposé

Faits le 30 décembre 2026 : la sauvegarde aux drapeaux, le style photoréaliste, le départ à Vissoie, le frein à main qui reste serré, l'atelier qui ne montre que ce qu'on voit, la poussière, la boue et les fumées.

1. **La conduite vivante** : perfectionner d'abord les trois routes d'essai (dont les passages avec une roue dans le vide), puis étendre la piste d'essai à toute la carte, selon les niveaux
2. **L'eau** : torrents vivants, eau de glacier, lacs coupés au bord, chutes d'eau. Avec, les tunnels des bisses et les rigoles en bois des chemins. Puis les nuages qu'on dépasse et les particules
3. **Les villages fidèles aux photos**, avec Chandolin, et un petit garage dans chacun
4. **Les freins** comme pièces, un par roue
5. **La saleté** : la jeep est dessinée et se peint (fait le 31 décembre 2026). Ensuite, elle se salit avec précision et passe au **carwash**
6. **L'essence** : consommation, jerricans, réservoirs, porte-jerricans
7. **La batterie**, et des phares de plusieurs sortes
8. **L'huile, les pneus** et le diagnostic à l'oreille
9. **Treuil et snorkel à monter**, sonder et baliser
10. **Ouvrir des passages** : tronc à couper, trou à combler, et ils restent
11. **Animaux, jumelles et appareils photo**, avec l'album
12. **Carte papier, marques sur la jeep**
13. **Carrosserie et galeries de toit** : avant, capot, portières, et les épaves où les trouver
14. **Grimper et descendre en rappel**, dont le sommet du Toûno

Petite correction au passage : le jeu dit encore qu'un objet est trop lourd « seul » ou « même à deux ».

### Première version jouable

- **Dedans** : la jeep, la grande carte, 2 joueurs, boue, rocher et gué, une vingtaine de pièces, le treuil, la crevaison, 1 épave à fouiller
- **Plus tard** : 4 joueurs, remorque, finition des autres lieux, voix de proximité et talkies
- **Exclu** : autres modèles de voiture, convoi, combat, faim et soif, chrono, emotes, tâches obligatoires à deux, démontage boulon par boulon, marques réelles

### Commandes du prototype

| À pied | | Au volant | |
|---|---|---|---|
| ZQSD, WASD ou flèches | Marcher | ZQSD, WASD ou flèches | Conduire |
| Maj | Courir | Espace | Frein à main, tant qu'on appuie |
| | | S + Espace | Frein à main serré : il le reste, même quand on descend. Pour le desserrer, Espace suffit |
| E | Ramasser, monter dans la jeep (à gauche conduire, à droite passager), ouvrir le capot ou le coffre qu'on regarde | E | Rapport supérieur, ou descendre si on regarde la poignée |
| | | Q (A en AZERTY) | Rapport inférieur, puis marche arrière |
| G | Poser l'objet tenu | X | Levier 4x4 |
| I | Inventaire. Échap ferme aussi | L | Gamme courte |
| Tab | Coffre ouvert : passer du coffre au sac | B | Bloquer les différentiels |
| E, en regardant le toit | Attacher ce qu'on porte, ou prendre l'objet visé | P | Dégonfler ou regonfler |
| R | Monter ou démonter la pièce visée | C | Changer de caméra |
| K | Cric | J | Remettre la jeep sur ses roues, ou la sortir de la rivière |
| F | Lampe de poche, si on l'a sur soi | F | Phares et feux arrière |
| M | Faire venir ou arrêter la pluie (essai) | M | Pluie (essai) |
| U | Pont élévateur, au garage | | |
| H | Chaîne, au garage : poser le bloc du coffre, sortir, remettre ou échanger le moteur | | |
| P | À l'atelier : peindre la jeep. Molette pour la teinte, B brillant ou mat, E la pièce visée, T toute la voiture | | |
| O | Panneau : réglages, ma partie, jouer à deux | O | Panneau : réglages, ma partie, jouer à deux |

**Voler**, pour visiter la carte pendant qu'on construit le jeu : bouton « Voler » du panneau O. WASD pour avancer, Espace pour monter, Ctrl pour descendre, Maj pour aller six fois plus vite, molette pour régler la vitesse. De 108 à 650 km/h au départ, jusqu'à 2 160 km/h. Le relief soulève celui qui vole, on ne passe pas dessous. « Se poser » ramène au sol juste en dessous.

## 12. Principaux risques

| Risque | Réponse |
|---|---|
| Le projet est trop gros | Toute la carte en relief simple, puis un seul lieu fini à la fois, en commençant par Vissoie |
| La grande carte paraît vide | Quelque chose à voir ou à franchir toutes les deux ou trois minutes. On ouvre les pistes d'un lieu quand il est rempli |
| Le réalisme coûte trop cher, en travail ou en fluidité | Objets photographiés déjà faits, et un essai mesuré sur 200 m avant d'étendre |
| La physique est réaliste mais pénible | Tester tôt avec des gens, dès l'étape 1 |
| Physique, réseau et sol déformable se combinent mal | Essayé le 29 décembre 2026 : jeep et sol restent identiques entre deux jeux. À confirmer sur deux vrais PC |
| Le guide s'ennuie | Lui donner des actions : sonder, ancrer, poser, baliser |
| Le genre se remplit en 2027 | Montrer d'abord le guidage et la mécanique, pas seulement le paysage |

## 13. Décisions

**Prises le 30 décembre 2026** : une seule carte immense et ouverte, où tout ce qu'on voit est accessible, une image réaliste, pas de gestes de guidage, aucune tâche obligatoire à deux. La carte est le val d'Anniviers revisité, 18 × 23 km, Zinal au centre, entouré par la mer, avec le Cervin à l'horizon. **Un seul modèle de voiture**, avec des pièces dessinées pour elle. **On n'enregistre qu'aux drapeaux des alpages et du garage.** Des villages fidèles aux photos satellites, Chandolin compris. **Style photoréaliste**, sans photo collée au sol. **Aucune quête.** Départ dans un simple garage à Vissoie. Un frein à main qui reste serré avec S + Espace, et qu'Espace seul desserre.

**À prendre :**

| Question | Proposition |
|---|---|
| Caméra | Intérieure au volant, libre en mode photo |
| Peut-on perdre son véhicule ? | Non, jamais |

## Sources

- [over the hill sur Steam](https://store.steampowered.com/app/2929250/over_the_hill/)
- [over the hill, date et contenu (GamingOnLinux)](https://www.gamingonlinux.com/2026/08/the-chilled-co-op-off-roading-game-over-the-hill-arrives-october-14/page=1/)
- [over the hill, un million de listes de souhaits (PC Gamer)](https://www.pcgamer.com/games/sim/the-vibey-offroading-game-with-more-than-a-million-steam-wishlists-has-a-release-date/)
- [over the hill, critique de Stadion](https://www.stadiongaming.eu/en/news/over-the-hill-review-slow-roads-good-friends-not-much-else)
- [over the hill, critique de GamesRadar](https://store.steampowered.com/news/group/38509069/view/692023294602248661)
- [over the hill, critique de TechRadar](https://www.techradar.com/gaming/over-the-hill-review)
- [Relief swissALTI3D (swisstopo)](https://www.swisstopo.admin.ch/fr/modele-altimetrique-swissalti3d)
- [Bâtiments suisses en 3D, swissBUILDINGS3D (swisstopo)](https://www.swisstopo.admin.ch/en/landscape-model-swissbuildings3d-3-0-beta)
- [Conditions d'utilisation des données de swisstopo](https://www.swisstopo.admin.ch/fr/conditions-utilisation-geodonnees-et-geoservices-gratuit)
- [Licence de Poly Haven](https://polyhaven.com/license)
- [Procedural Vegetation Editor (Epic)](https://dev.epicgames.com/documentation/unreal-engine/procedural-vegetation-editor-in-unreal-engine?lang=en-US)
- [Off-Road With Your Friends](https://store.steampowered.com/app/5524900)
- [Hold My Winch!](https://store.steampowered.com/app/4116630)
- [Car Mechanic Simulator 2027](https://store.steampowered.com/app/2692660)
- [TerraMech, sol déformable pour Unreal](https://forums.unrealengine.com/t/zerstorengames-terramech-deformable-terrain-and-mud-physics-for-chaos-offroad-vehicles/2847107)
- [Réseau et véhicules Chaos (forum Epic)](https://forums.unrealengine.com/t/new-network-physics-component-breaks-chaos-vehicle-movement-componet/1926841)
- [Prérequis Visual Studio pour Unreal (Epic)](https://dev.epicgames.com/documentation/unreal-engine/setting-up-visual-studio-development-environment-for-cplusplus-projects-in-unreal-engine?lang=en-US)
- [Erreurs de compilation et accents dans le chemin (forum Epic)](https://forums.unrealengine.com/t/build-error-with-accented-characters-on-file-path/341908)
- [Unreal Engine 5, versions (Wikipedia)](https://en.wikipedia.org/wiki/Unreal_Engine_5)
