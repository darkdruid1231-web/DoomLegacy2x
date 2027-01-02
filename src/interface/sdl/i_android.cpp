// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2027 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief What the game needs of Android itself: its files, starting again, adding games.

#include <jni.h>
#include <stdlib.h>
#include <string>
#include <unistd.h>
#include <vector>

#include <SDL3/SDL.h>

#include "i_android.h"

/// In the app, and read as ordinary files by the game.
static const char *const PACKED[] = {"legacy.wad", "TimGM6mb.sf2", "freedoom1.wad"};
/// Names the build these are from, and is unpacked last.
static const char STAMP[] = "stamp.txt";

static std::string TextOf(const std::string &file)
{
    std::size_t n = 0;
    void *data = SDL_LoadFile(file.c_str(), &n);
    const std::string text(data ? static_cast<const char *>(data) : "", data ? n : 0);
    SDL_free(data);
    return text;
}

/// A name without a folder is looked for in the app when there is no such file.
static bool Unpack(const std::string &name, const std::string &to)
{
    SDL_IOStream *in = SDL_IOFromFile(name.c_str(), "rb");
    if (!in)
        return false;
    SDL_IOStream *out = SDL_IOFromFile(to.c_str(), "wb");
    std::vector<char> part(1 << 18);
    bool good = out != NULL;
    while (good)
    {
        const std::size_t n = SDL_ReadIO(in, part.data(), part.size());
        if (!n)
            break;
        good = SDL_WriteIO(out, part.data(), n) == n;
    }
    good = good && SDL_GetIOStatus(in) == SDL_IO_STATUS_EOF;
    SDL_CloseIO(in);
    if (out)
        good = SDL_CloseIO(out) && good;
    return good;
}

void I_AndroidStart()
{
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1"); // it is Esc
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");

    const char *inside = SDL_GetAndroidInternalStoragePath(), *outside = SDL_GetAndroidExternalStoragePath();
    if (!inside)
        return;
    // A computer on the cable can see the outside one: games may be put there, and saved games and
    // the log files taken.  It can be missing.
    const std::string data = inside, home = outside && SDL_GetAndroidExternalStorageState() ? outside : inside;

    const std::string have = TextOf(data + "/" + STAMP), want = TextOf(STAMP);
    if (have != want || want.empty())
    {
        bool all = true;
        for (const char *name : PACKED)
            if (!Unpack(name, data + "/" + name))
            {
                SDL_Log("Could not unpack %s: %s", name, SDL_GetError());
                all = false;
            }
        if (all)
            Unpack(STAMP, data + "/" + STAMP);
    }
    if (chdir(data.c_str()))
        SDL_Log("No folder %s", data.c_str());
    setenv("HOME", home.c_str(), 1);
    setenv("DOOMWADDIR", home.c_str(), 1);
}

//===========================================================================
//  The Java side: android/app/src/main/java/org/doomlegacy/game/DoomActivity.java
//===========================================================================

static void Call(const char *method, const std::vector<std::string> *args = NULL)
{
    JNIEnv *env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());
    jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (!env || !activity)
        return;
    jclass type = env->GetObjectClass(activity);
    jmethodID id = env->GetMethodID(type, method, args ? "([Ljava/lang/String;)V" : "()V");
    if (id && args)
    {
        jclass string = env->FindClass("java/lang/String");
        jobjectArray list = env->NewObjectArray(jsize(args->size()), string, NULL);
        for (std::size_t i = 0; i < args->size(); i++)
        {
            jstring s = env->NewStringUTF(args->at(i).c_str());
            env->SetObjectArrayElement(list, jsize(i), s);
            env->DeleteLocalRef(s);
        }
        env->CallVoidMethod(activity, id, list);
    }
    else if (id)
        env->CallVoidMethod(activity, id);
    if (env->ExceptionCheck())
    {
        env->ExceptionDescribe();
        env->ExceptionClear();
    }
    env->DeleteLocalRef(type);
    env->DeleteLocalRef(activity);
}

/// Java ends the process.  If it does not, this does.
static void Gone()
{
    sleep(5);
    _exit(0);
}

void I_AndroidRestart(const std::vector<std::string> &args)
{
    Call("restart", &args);
    Gone();
}

void I_AndroidQuit()
{
    Call("quit");
    Gone();
}

void I_AndroidAddGames()
{
    Call("addGames");
}
