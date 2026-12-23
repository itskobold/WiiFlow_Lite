/****************************************************************************
 * Copyright (C) 2012 FIX94
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 ****************************************************************************/
#include <cstdio>
#include <algorithm>
#include <fstream>

#include "MusicPlayer.hpp"
#include "SoundHandler.hpp"
#include "devicemounter/DeviceHandler.hpp"
#include "list/ListGenerator.hpp"
#include "gui/text.hpp"
#include "gecko/gecko.hpp"

#define	MUSIC_DEPTH 10
/* At start the music and the soundscape fade in over this many Ticks (frames): about 6 seconds, so a
   loud song can't start at full volume. Squared, so the start of the fade is gentlest. */
#define STARTUP_FADE_TICKS	360
Musicplayer MusicPlayer;

static vector<string> FileNames;
static vector<string>::const_iterator CurrentFileName;

/* everything off: music and soundscape (WiiFlow is leaving) */
void Musicplayer::Cleanup()
{
	CleanupMusic();
	CloseSoundscape();
	SoundscapePending = false;
}

/* the music only: Init starts the song list again, and the soundscape fades in again */
void Musicplayer::CleanupMusic()
{
	Stop();
	DisplayTime = 0;
	CurrentPosition = 0;
	MusicChanged = false;
	MusicStopped = true;
	FileNames.clear();
}

static inline void FileNameAdder(char *Path)
{
	/* No need for more checks */
	FileNames.push_back(Path);
}

void Musicplayer::Init(Config &cfg, const string& musicDir, const string& themeMusicDir) 
{
	if(usingPlaylist)
	{
		InitPlaylist(cfg, curPlaylist, pl_device);
		return;
	}
	CleanupMusic();
	FadeRate = cfg.getInt("GENERAL", "music_fade_rate", 8);
	Volume = cfg.getInt("GENERAL", "sound_volume_music", 255);

	MusicFile.SetVoice(0);
	SetVolume(0);

	vector<string> Types = stringToVector(".mp3|.ogg", '|');
	GetFiles(musicDir.c_str(), Types, FileNameAdder, false, MUSIC_DEPTH);
	GetFiles(themeMusicDir.c_str(), Types, FileNameAdder, false, MUSIC_DEPTH);
	Shuffle = cfg.getBool("GENERAL", "randomize_music", true);
	if(Shuffle && FileNames.size() > 0)
	{
		srand(unsigned(time(NULL)));
		random_shuffle(FileNames.begin(), FileNames.end());
	}
	usingPlaylist = false;
	OneSong = (FileNames.size() == 1);
	CurrentFileName = FileNames.begin();
}

int Musicplayer::InitPlaylist(Config &cfg, const char *playlist, u8 device)
{
	std::ifstream filestr;
	filestr.open(playlist);
	
	if(filestr.fail())
		return 0;
		
	filestr.seekg(0, std::ios_base::end);
	int size = filestr.tellg();
	if(size <= 0)
		return -1;
	filestr.seekg(0, std::ios_base::beg);
	
	string song;
	FileNames.clear();
	while(!filestr.eof()) 
	{
		getline(filestr, song, '\r');
		if(song.find(".mp3") == string::npos && song.find(".ogg") == string::npos)// if not song path continue to next line
			continue;
		while(song.find("\\") != string::npos)// convert all '\' to '/'
		{
			//song.replace(song.find("\\"), 1, "/");
			song[song.find("\\")] = '/';
		}
		string::size_type p = song.find("/");// remove drive letter and anything else before first /
		song.erase(0, p);
		const char *songPath = fmt("%s:%s", DeviceName[device], song.c_str());
		FileNames.push_back(songPath);
	}
	filestr.close();
	
	curPlaylist = playlist;
	usingPlaylist = true;
	pl_device = device;
	Shuffle = cfg.getBool("GENERAL", "randomize_music", true);
	if(Shuffle && FileNames.size() > 0)
	{
		srand(unsigned(time(NULL)));
		random_shuffle(FileNames.begin(), FileNames.end());
	}
	OneSong = (FileNames.size() == 1);
	CurrentFileName = FileNames.begin();
	LoadCurrentFile();
	return 1;
}

void Musicplayer::SetFadeRate(u8 faderate)
{
	FadeRate = faderate;
}

/* path: the sound (an mp3), looped. What plays now fades out first; the new one starts silent and
   fades in with the music. The same path again is only loaded if it isn't playing. */
void Musicplayer::SetSoundscape(const char *path)
{
	if(SoundscapePath == path && SoundscapeLoaded)
		return;
	SoundscapePath = path;
	SoundscapePending = true;
}

/* The file is closed, for when its drive is about to go; it's loaded again (one try) once the music
   may play */
void Musicplayer::CloseSoundscape()
{
	SoundscapeFile.FreeMemory();
	SoundscapeLoaded = false;
	SoundscapeCurrentVolume = 0;
	SoundscapePending = !SoundscapePath.empty();
}

void Musicplayer::LoadSoundscape()
{
	CloseSoundscape();
	SoundscapePending = false;
	if(SoundscapePath.empty())
		return;
	if(!SoundscapeFile.Load(SoundscapePath.c_str()))
	{
		gprintf("Soundscape: %s not loaded\n", SoundscapePath.c_str());
		return;
	}
	/* GuiSound::IsLoaded() is only for sounds held in memory: a streamed file needs its own flag */
	SoundscapeLoaded = true;
	gprintf("Soundscape: %s, volume %i\n", SoundscapePath.c_str(), SoundscapeVolume);
	SoundscapeFile.SetLoop(1);// the decoder exists now: loop it
	SoundscapeFile.SetVolume(0);
	SoundscapeFile.Play(0);
}

/* volume as far as the start-up fade has got */
u8 Musicplayer::StartupTarget(u8 volume)
{
	if(StartupTicks >= STARTUP_FADE_TICKS)
		return volume;
	float f = (float)StartupTicks / (float)STARTUP_FADE_TICKS;
	return (u8)((float)volume * f * f);
}

void Musicplayer::TickSoundscape(bool attenuate)
{
	if(SoundscapePending && !attenuate && (!SoundscapeLoaded || SoundscapeCurrentVolume == 0))
		LoadSoundscape();
	if(!SoundscapeLoaded)
		return;
	/* a looped sound only ends when its file can't be read any more: the drive is gone */
	SoundDecoder *decoder = SoundHandle.Decoder(SoundscapeFile.GetVoice());
	if(decoder == NULL || (decoder->IsEOF() && !SoundscapeFile.IsPlaying()))
	{
		gprintf("Soundscape: %s can't be read any more\n", SoundscapePath.c_str());
		CloseSoundscape();
		SoundscapePending = false;
		return;
	}
	u8 target = attenuate || SoundscapePending ? 0 : StartupTarget(SoundscapeVolume);
	int v = SoundscapeCurrentVolume;
	int step = FadeRate > 0 ? FadeRate : 1;
	if(v < target)
		v = v + step > target ? target : v + step;
	else if(v > target)
		v = v - step < target ? target : v - step;
	SoundscapeCurrentVolume = v;
	SoundscapeFile.SetVolume(SoundscapeCurrentVolume);
	/* stopped by Stop or Pause: on again once the music may play */
	if(!attenuate && !SoundscapeFile.IsPlaying())
		SoundscapeFile.Play(SoundscapeCurrentVolume);
}

void Musicplayer::SetMaxVolume(u8 volume)
{
	Volume = volume;
	SetVolume(volume);
}

void Musicplayer::SetVolume(u8 volume)
{
	CurrentVolume = volume;
	MusicFile.SetVolume(CurrentVolume);
}

void Musicplayer::SetResampleSetting(bool resample)
{
	ResampleSetting = resample;
}

void Musicplayer::Previous()
{
	if(FileNames.empty() || PosFromPrevFile())
		return;

	if(CurrentFileName == FileNames.begin())
		CurrentFileName = FileNames.end();
	--CurrentFileName;
	LoadCurrentFile();
}

void Musicplayer::Next()
{
	if(FileNames.empty() || PosFromPrevFile())
		return;

	++CurrentFileName;
	if(CurrentFileName == FileNames.end())
	{
		/* played through: a new order, not starting with the song just played */
		if(Shuffle && FileNames.size() > 2)
		{
			string last = FileNames.back();
			random_shuffle(FileNames.begin(), FileNames.end());
			if(FileNames.front() == last)
				swap(FileNames.front(), FileNames.back());
		}
		CurrentFileName = FileNames.begin();
	}
	LoadCurrentFile();
}

bool Musicplayer::PosFromPrevFile()
{
	if(!CurrentPosition)
		return false;

	MusicFile.Load((*CurrentFileName).c_str());
	SoundDecoder *decoder = SoundHandle.Decoder(MusicFile.GetVoice());
	if(decoder != NULL)// NULL: the song can't be read any more
	{
		SoundLock lock;
		decoder->Seek(CurrentPosition);
	}
	SetVolume(CurrentVolume);
	MusicFile.Play();
	CurrentPosition = 0;
	MusicStopped = false;
	MusicChanged = false;
	return true;
}

void Musicplayer::Stop()
{
	CloseSoundscape();// a game starts: quiet now, and back with the music if it doesn't
	if(!MusicFile.IsPlaying())
		return;
	MusicFile.Pause();// pause for now
	CurrentPosition = SoundHandle.Decoder(MusicFile.GetVoice())->Tell();
	MusicFile.FreeMemory();// does MusicFile.Stop() then frees mem
	MusicStopped = true;
}

void Musicplayer::Pause()
{
	SoundscapeFile.Pause();
	if(!MusicFile.IsPlaying())
		return;
	MusicFile.Pause();
}

void Musicplayer::Resume()
{
	if(SoundscapeLoaded)
		SoundscapeFile.Play(SoundscapeCurrentVolume);
	MusicFile.Resume();
}

void Musicplayer::Tick(bool attenuate)// attenuate means fade to zero volume
{
	if(StartupTicks < STARTUP_FADE_TICKS && !attenuate)
		++StartupTicks;
	TickSoundscape(attenuate);
	if(FileNames.empty())
		return;
	u8 target = StartupTarget(Volume);
	if(!attenuate && CurrentVolume < target)
		SetVolume(CurrentVolume + FadeRate > target ? target : CurrentVolume + FadeRate);
	else if(attenuate && CurrentVolume > 0)
		SetVolume(CurrentVolume - FadeRate < 0 ? 0 : CurrentVolume - FadeRate);
	if(!attenuate && !MusicFile.IsPlaying())
		Next();
}

/* A song that won't load (damaged, or not really an mp3/ogg) is dropped from the list without a
   word. At most 3 tries per call, so a run of bad files can't hold up a frame: Tick goes on with the
   next ones a frame later. */
void Musicplayer::LoadCurrentFile()
{
	for(int tries = 0; tries < 3 && !FileNames.empty(); ++tries)
	{
		if(LoadFile(CurrentFileName->c_str()))
			return;
		if(FileNames.size() == 1 && *CurrentFileName == PLUGIN_DOMAIN)
			return;
		vector<string>::iterator bad = FileNames.begin() + (CurrentFileName - FileNames.begin());
		CurrentFileName = FileNames.erase(bad);
		if(CurrentFileName == FileNames.end())
			CurrentFileName = FileNames.begin();
		OneSong = (FileNames.size() == 1);
	}
}

bool Musicplayer::LoadFile(const char *name, bool display_change)
{
	if(FileNames.empty())
	{
		FileNames.push_back(PLUGIN_DOMAIN);
		CurrentFileName = FileNames.begin();
	}
	else if(FileNames.size() == 1 && strcmp(name, PLUGIN_DOMAIN) == 0)
	{
		MusicFile.FreeMemory();// GuiSound is MusicFile in gui_sound.cpp
		MusicStopped = true;
		return false;
	}
	if(!MusicFile.Load(name))
	{
		MusicStopped = true;
		return false;
	}
	SetVolume(CurrentVolume);
	MusicFile.Play();
	CurrentPosition = 0;
	MusicStopped = false;
	MusicChanged = display_change;
	return true;
}

void Musicplayer::ReLoadCurrentFile()
{
	char curFile[1024];
	strcpy(curFile, MusicFile.GetName());
	if(strlen(curFile) == 0)
		return;
	Stop();
	LoadFile(curFile, false);
}
	
/* For our GUI */
wstringEx Musicplayer::GetFileName()
{
	wstringEx CurrentFile;
	string CurrentFileStr((*CurrentFileName).begin()+(*CurrentFileName).find_last_of('/')+1, 
			(*CurrentFileName).begin()+(*CurrentFileName).find_last_of('.'));
	CurrentFile.fromUTF8(CurrentFileStr.c_str());
	return CurrentFile;
}

bool Musicplayer::SongChanged()
{
	if(!MusicChanged)
		return false;
	MusicChanged = false;
	return true;
}
