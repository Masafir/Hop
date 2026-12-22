<p align="center"><img src="assets/hop.png" width="112" alt=""></p>
<h1 align="center">Hop</h1>

<p align="center">Barre de recherche native pour Windows 11 : <code>Alt+Espace</code>, quelques lettres, <code>Entrée</code>.</p>

<p align="center">
  <a href="https://github.com/Masafir/Hop/releases/download/v1.1.0/Hop-1.1.0-Setup.exe"><img src="https://img.shields.io/badge/T%C3%A9l%C3%A9charger-Hop%201.1.0-2D68DC?style=for-the-badge&logo=windows11" alt="Télécharger Hop"></a>
</p>

<p align="center"><img src="assets/captures/recherche.jpg" width="820" alt="« gestionaire » tapé avec une faute : les bons résultats sortent quand même"></p>

L'installateur ne demande pas les droits administrateur. Il n'est pas signé : Windows peut afficher un
avertissement SmartScreen. Nouveautés : [CHANGELOG.md](CHANGELOG.md).

C++20, Win32, Direct2D/DirectWrite. Pas de .NET, pas d'Electron, pas d'accès réseau
(sauf si tu choisis « Chercher sur le web », qui ouvre ton navigateur).

## En images

Le verre n'a pas de couleur à lui : il prend celles du fond, et passe en clair ou en sombre tout seul.

| | |
|---|---|
| ![Boutons dossier et administrateur](assets/captures/emplacement.jpg)<br>**Ouvrir l'emplacement ou exécuter en administrateur** | ![Calcul](assets/captures/calcul.jpg)<br>**Calculer, `Entrée` copie le résultat** |
| ![Paramètres Windows](assets/captures/parametres.jpg)<br>**Aller droit au bon paramètre Windows** | ![Favoris](assets/captures/clair.jpg)<br>**Tes favoris dès l'ouverture, ici en verre clair** |

## Ce qu'elle trouve

- **Applications** du menu Démarrer et du Microsoft Store
- **Programmes de tout le PC** : les `.exe` de tous les disques fixes, versions portables comprises
- **Jeux** Steam et Epic installés, plus ceux reconnus par leurs raccourcis (Ubisoft, Riot, EA, GOG, dossiers `Games`)
- **Commandes** : corbeille, vider la corbeille, veille, éteindre, redémarrer, verrouiller, dossiers courants
- **Paramètres Windows** : son, affichage, Bluetooth, mises à jour…
- **Bureau** : fichiers, et raccourcis rangés dans ses sous-dossiers
- **Calculs** : `12*3,5`, `2^10` ; `Entrée` copie le résultat

Les accents sont facultatifs, les petites fautes tolérées (`corbeile`), les initiales comprises
(`vscode` pour Visual Studio Code). Ce que tu lances souvent remonte. `jeux` liste tous les jeux,
les derniers joués en premier.

## Touches

| Touche | Effet |
|---|---|
| `Alt+Espace` | ouvrir / fermer (`Ctrl+Maj+Espace` si déjà pris) |
| `↑` `↓` `Tab` molette | choisir |
| `Entrée` ou clic | lancer |
| `Ctrl+Entrée` ou bouton dossier | ouvrir l'emplacement dans l'Explorateur |
| `Ctrl+Maj+Entrée` ou bouton bouclier | exécuter en administrateur (`.exe`, `.bat`, `.cmd`) |
| `Ctrl+D` ou étoile | ajouter aux favoris, ou retirer |
| `Ctrl+,` ou roue dentée | ouvrir les réglages |
| `Échap` | fermer |

Le raccourci est ignoré pendant un jeu en plein écran exclusif.

Clic droit sur l'icône près de l'horloge : ouvrir, réglages, actualiser, lancer avec Windows, quitter.

## Réglages

Une fenêtre à part, ouverte par la roue dentée de la barre ou `Ctrl+,` :

- **Favoris** : programme, fichier, dossier, adresse ou appli déjà trouvée, dans l'ordre voulu. Ils s'affichent dès
  l'ouverture de la barre. Hop n'en contient aucun au départ.
- **Disques** : ceux à parcourir, et les dossiers à ignorer
- **Général** : lancer avec Windows, effacer l'historique

<p align="center"><img src="assets/captures/reglages.jpg" width="720" alt="La fenêtre de réglages, page Favoris"></p>

## Parcours des disques

À chaque démarrage, Hop parcourt les disques fixes en tâche de fond, à priorité minimale. La barre
affiche l'avancement et reste utilisable ; la liste du démarrage précédent sert en attendant. Les dossiers
système et techniques (Windows, `node_modules`, fichiers temporaires…) sont ignorés, tout comme les clés USB et les lecteurs réseau. « Actualiser l'index » relance le parcours.

## Données

Dans `%LOCALAPPDATA%\Hop`, rien ne quitte le PC :

- `usage.tsv` : historique des lancements et des recherches qui y ont mené (« Effacer l'historique » le supprime)
- `raccourcis.txt` : tes favoris, un par ligne (`nom = cible`)
- `reglages.txt` : disques et dossiers ignorés
- `programmes.txt` : liste des programmes trouvés sur les disques

Pour accorder le verre au fond, Hop relève à l'ouverture la couleur moyenne de l'écran sous la barre (16 × 12 cases,
en mémoire seulement, jamais enregistrées).

## Compiler

```powershell
.\build.ps1
```

Résultat : `dist\Hop.exe`. Installateur et zip portable : `.\packaging\build-release.ps1` (Inno Setup 6).
Tests du moteur : `build\Release\HopTests.exe`. Recherche sans fenêtre : `dist\Hop.exe --query corbeille | Out-String`.

| Dossier | Rôle |
|---|---|
| `src/core` | inventaire, recherche, parcours des disques, favoris, historique ; sans interface |
| `src/ui` | barre, fenêtre de réglages, icône de notification, travaux en arrière-plan |
| `tests` | tests du moteur sur un inventaire fictif |
