// 1x config files and console lines still work: renamed 1x cvars act on their 2x counterpart, and
// 1x cvars that 2x does not have are accepted (1x consvar_t names: r_main.c, v_video.c, m_menu.c ...).
#include <gtest/gtest.h>

#include "command.h"
#include "doomdef.h"

namespace
{
consvar_t cv_testfreelook = {"allowfreelook", "0", 0, CV_OnOff};
consvar_t cv_testsens = {"mousesensx2", "10", 0, CV_Unsigned};
bool registered = false;
} // namespace

class LegacyCvar : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        COM.Init();
        if (!registered)
        {
            cv_testfreelook.Reg();
            cv_testsens.Reg();
            registered = true;
        }
        cv_testfreelook.Set(0);
        cv_testsens.Set(10);
    }
};

TEST_F(LegacyCvar, RenamedCvarSetsTheNewOne)
{
    COM.AppendText("allowmlook 1\n");
    COM.BufExecute();
    EXPECT_EQ(1, cv_testfreelook.value);
    COM.AppendText("mouse2sensx 25\n");
    COM.BufExecute();
    EXPECT_EQ(25, cv_testsens.value);
}

TEST_F(LegacyCvar, TheOldNameIsCaseInsensitiveLikeEveryCvar)
{
    COM.AppendText("AllowMLook 1\n");
    COM.BufExecute();
    EXPECT_EQ(1, cv_testfreelook.value);
}

TEST_F(LegacyCvar, ACvarOnlyOldVersionsHaveIsAcceptedAndChangesNothing)
{
    COM.AppendText("vid_wait 1\n");
    COM.BufExecute();
    COM.AppendText("watereffect 2\n");
    COM.BufExecute();
    EXPECT_EQ(0, cv_testfreelook.value);
    EXPECT_EQ(10, cv_testsens.value);
}

// the menus used to go from 0.4 to 26215, the inner form of the number
TEST_F(LegacyCvar, ANumberWithDecimalsGoesUpAndDownInSmallSteps)
{
    static consvar_t cv_decimal = {"testdecimal", "0.4", CV_FLOAT, NULL};
    cv_decimal.Reg();
    cv_decimal.AddValue(1);
    EXPECT_STREQ("0.45", cv_decimal.str);
    cv_decimal.AddValue(-2);
    EXPECT_STREQ("0.35", cv_decimal.str);
    cv_decimal.AddValue(-100);
    EXPECT_STREQ("0.00", cv_decimal.str);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
