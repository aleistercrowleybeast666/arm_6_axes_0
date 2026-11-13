#include "robot_hw_config.h"
#include "hmi_gui.h"
#include "text_format.h"
#include <string.h>
#include <math.h>
#define BIT(n) (1UL << (n))
/* Native pages 0 and 1 are aliases of one directory; legacy isolated menus
 * retain their old file-only indexing. selected remains a custom-file index. */
static bool Unified(const HmiGui*g){return g->local_navigation&&(g->page==GUI_OPERATIONS||g->page==GUI_FILES);}
static unsigned DirectoryCount(const StorageSnapshot*s){return 4U+(s->mounted&&s->count<=MAX_CUSTOM_TRACKS?s->count:0U);}
static const char*BuiltinName(unsigned i,bool en){static const char*zh[]={"回待命","小蛋糕","中蛋糕","大蛋糕"};static const char*english[]={"Home","Factory small","Factory medium","Factory large"};return i<4?(en?english[i]:zh[i]):"";}
static const char*DirectoryName(unsigned i,const StorageSnapshot*s,bool en){if(i<4)return BuiltinName(i,en);i-=4;return s->mounted&&s->count<=MAX_CUSTOM_TRACKS&&i<s->count&&Storage_IsSafeName(s->names[i])?s->names[i]:"";}
static bool Busy(const AppSnapshot *a)
{
    return a->path_active || a->operation.file_state == OP_FILE_PENDING || a->startup == STARTUP_TO_HOME || a->robot == ROBOT_RUNNING || a->robot == ROBOT_STARTUP ||
           (a->operation.state != OP_IDLE && a->operation.state != OP_DONE && a->operation.state != OP_ERROR);
}
static bool DeveloperIdle(const HmiGui *g, const LocalUi *u, const AppSnapshot *a)
{
    return a->robot == ROBOT_DISABLED && !u->device.output_armed && !Busy(a) &&
        !g->waiting && !g->wait_ticket && !u->pending_command && !g->stop_pending;
}
/* PID service owns its power lease. A powered GUI trial must retain RUN/STOP
 * controls; ordinary DeveloperIdle deliberately requires output unarmed. */
static bool PidPageIdle(const HmiGui *g,const LocalUi *u,const AppSnapshot *a)
{
 return a->robot==ROBOT_DISABLED && !Busy(a) && !g->waiting && !g->wait_ticket &&
        !u->pending_command && !g->stop_pending;
}
static bool Terminal(const AppSnapshot *a)
{
    return a->robot == ROBOT_FAULT || a->operation.state == OP_DONE || a->operation.state == OP_ERROR || a->robot == ROBOT_SOFT_STOPPED;
}
static bool OfflineStartupFailure(const LocalUi *u, const AppSnapshot *a)
{
    return a->startup == STARTUP_FAILED && a->robot == ROBOT_DISABLED && !u->device.output_armed;
}
static bool StartupErrorOnly(const LocalUi *u, const AppSnapshot *a)
{
    return OfflineStartupFailure(u, a) && a->operation.state == OP_ERROR && !a->operation.storage_only &&
           a->operation.file_kind == OP_FILE_NONE;
}
static bool ResultBlocks(const HmiGui *g, const LocalUi *u, const AppSnapshot *a)
{
    return Terminal(a) && !(g->offline_startup_dismissed && StartupErrorOnly(u, a));
}
static bool FileCommand(AppCommandType command)
{
    return command == CMD_SCAN_TRACKS || command == CMD_DELETE_CUSTOM || command == CMD_RECORD_FINISH;
}
static bool FileValid(const HmiGui *g, const StorageSnapshot *s)
{
    return s->mounted && s->count <= MAX_CUSTOM_TRACKS && g->selected < s->count &&
           Storage_IsSafeName(s->names[g->selected]);
}
static bool CustomValid(const HmiGui *g, const StorageSnapshot *s)
{
    if (!s->mounted || s->count > MAX_CUSTOM_TRACKS || !Storage_IsSafeName(g->custom))
        return false;
    for (unsigned i = 0; i < s->count; ++i)
        if (!strcmp(g->custom, s->names[i]))
            return true;
    return false;
}
static bool CanStart(const HmiGui *g, const LocalUi *u, const AppSnapshot *a, const StorageSnapshot *s)
{
    /* Only raw custom paths: legacy recipes also require force/home steps. */
    if (!ARM_NO_MOTOR_BRINGUP && a->path_configured &&
        a->startup == STARTUP_UI_ONLY && a->robot == ROBOT_DISABLED)
        return !a->path_active && u->device.can_ready && !u->device.output_armed &&
               g->choice == CMD_EXEC_CUSTOM && CustomValid(g, s);
    if (ARM_SINGLE_AXIS_MODE || ARM_NO_MOTOR_BRINGUP) return false;
    if (a->startup != STARTUP_READY || a->robot != ROBOT_READY || !u->device.output_armed ||
        !u->device.motors_configured || !u->device.can_ready || u->device.online_motors != AXIS_COUNT)
        return false;
    if (g->choice == CMD_GO_HOME)
        return true;
    if (g->choice == CMD_EXEC_CUSTOM)
        return CustomValid(g, s);
    if (g->choice < CMD_EXEC_FACTORY_SMALL || g->choice > CMD_EXEC_FACTORY_LARGE || !s->mounted)
        return false;
    unsigned i = g->choice - CMD_EXEC_FACTORY_SMALL;
    const FactoryRecipe *recipe = FactoryRecipe_Get(i);
    return s->factory_available[i] && recipe && (!recipe->force_required ||
        (u->device.force_online && u->device.force_calibrated && u->device.force_valid));
}
HmiGuiMode HmiGui_Mode(const HmiGui *g, const LocalUi *u, const AppSnapshot *a)
{
    if (a->robot == ROBOT_FAULT) return g->fault_dismissed ? GUI_NORMAL : GUI_RESULT;
    if (g->dialog != GUI_NORMAL)
        return g->dialog;
    if (a->operation.state == OP_RECORDING)
        return GUI_RECORDING;
    if (Busy(a) || g->waiting || g->stop_pending || u->pending_command)
        return GUI_RUNNING;
    return ResultBlocks(g, u, a) || u->show_error || g->last_result != ARM_OK ? GUI_RESULT : GUI_NORMAL;
}
void HmiGui_Init(HmiGui *g)
{
    if (g)
        *g = (HmiGui){.choice = CMD_GO_HOME, .selected = GUI_NO_FILE, .revision = 1, .cursor = GUI_TEXT_FIELDS + 1};
}
void HmiGui_ResetLink(HmiGui *g, LocalUi *u)
{
    if (!g || !u)
        return;
    HmiDeveloper_Invalidate(&g->developer);
    HmiSingle_Close();HmiCascade_Close();
    g->dialog = GUI_NORMAL;
    g->page = GUI_OPERATIONS;
    if(g->local_navigation)g->navigation_resync=true;
    g->publish_token = 0;
    ++g->revision;
    /* Preserve the outstanding-command gate until the control-task revision acknowledges it. */
    if (!g->waiting && !u->pending_command)
    {
        u->page = UI_PAGE_ACTIONS;
        u->navigation_depth = 0;
    }
}
void HmiGui_ObserveNavigation(HmiGui *g,HmiDgus *h,LocalUi *u,const AppSnapshot *a)
{
    if(!g || !h || !u || !a || !h->secure.local_navigation || !h->secure.navigation_changed)return;
    /* Preserve the selected joint when leaving either cascade page. The old
     * developer page is now only a navigation hub; it must not silently reset
     * a J2..J6 trial to J1 when opening the PID editor or returning via the hub.
     * Closing still revokes the trial; this only preserves selection, not motion. */
    if(g->local_navigation && (g->page==10U || g->page==11U)) {
        static CascadeTrial selected_trial;
        HmiCascade_Get(&selected_trial);
        if(selected_trial.axis<AXIS_COUNT)g->developer.axis=(uint16_t)selected_trial.axis;
    }
    HmiSecure *s=&h->secure;s->navigation_changed=false;
    g->local_navigation=true;g->variant=s->observed_page<40U?s->observed_page/10U:(s->observed_page-40U)/2U;g->local_logical=s->observed_page<40U?s->observed_page%10U:10U+(s->observed_page-40U)%2U;
    HmiSingle_Close();HmiCascade_Close();HmiDeveloper_Invalidate(&g->developer);
    /* Browsing never submits a command, clears faults, or manufactures a confirmation. */
    if(g->local_logical==0U || g->local_logical==1U || g->local_logical>=7U) {
        g->dialog=GUI_NORMAL;
        g->page=(HmiGuiPage)g->local_logical;
        if(!g->waiting && !u->pending_command)u->navigation_depth=0;
        if(g->local_logical==7U && DeveloperIdle(g,u,a))
            (void)HmiDeveloper_Handle(&g->developer,HMI_DEV_ENTER,true,true);
        if(g->local_logical>=10U && PidPageIdle(g,u,a))
            HmiCascade_Open(g->developer.axis,s->session,u->device.now_ms);
        /* Page 8 is a read-only shared PID status view, never the old MIT slider. */
    }
    ++g->revision;
}
static uint32_t Controls(const HmiGui *g, const LocalUi *u, const AppSnapshot *a, const StorageSnapshot *s)
{
    if (g->local_navigation && g->page==9U)return 0;
    if (g->local_navigation && g->page==8U)return 0;
    if (g->local_navigation && (g->page==10U||g->page==11U))return PidPageIdle(g,u,a)?HmiCascade_Controls(g->page==10U):BIT(26);
    if (g->dialog != GUI_NORMAL)
    {
        uint32_t mask = BIT(5);
        if (!g->waiting && !u->pending_command && !Busy(a) && !ResultBlocks(g, u, a) && !g->stop_pending)
        {
            if (g->dialog == GUI_START_CONFIRM && CanStart(g, u, a, s)) mask |= BIT(4);
            if (g->dialog == GUI_DELETE_CONFIRM && FileValid(g, s)) mask |= BIT(14);
        }
        return mask;
    }
    uint32_t mask = BIT(0) | BIT(1);
    if(g->page==HMI_SINGLE_PAGE && a->robot==ROBOT_DISABLED && !Busy(a) && !g->waiting && !g->wait_ticket && !u->pending_command && !g->stop_pending) {
        return BIT(18)|BIT(19)|BIT(20)|BIT(25)|BIT(26)|BIT(28);
    }
    if (a->robot == ROBOT_FAULT) return mask | (g->fault_dismissed ? 0U : BIT(5));
    if (g->waiting || g->wait_ticket || u->pending_command || g->stop_pending)
        return mask;
    if (a->operation.state == OP_RECORDING)
        return mask | BIT(15) | BIT(16);
    if (Busy(a))
        return mask;
    if (ResultBlocks(g, u, a) || u->show_error || g->last_result != ARM_OK)
        return mask | BIT(5);
    if (g->developer_secure_channel && DeveloperIdle(g,u,a)) {
        mask |= BIT(17)|BIT(27); /* secure developer/single-axis entry */
        if (g->page == GUI_DEVELOPER && g->developer.active) {
            mask = BIT(18) | BIT(19) | BIT(20) | BIT(25) | BIT(26);
            if (g->developer.kp > 0U) mask |= BIT(21);
            if (g->developer.kp < HMI_DEV_KP_MAX) mask |= BIT(22);
            if (g->developer.kd_tenths > 0U) mask |= BIT(23);
            if (g->developer.kd_tenths < HMI_DEV_KD_TENTHS_MAX) mask |= BIT(24);
            return mask;
        }
    }
    if (Unified(g)) {
        unsigned total=DirectoryCount(s);
        mask |= BIT(3); /* Preview remains available when six-axis motion is blocked. */
        if(s->mounted)mask|=BIT(6);
        if(g->first>=GUI_FILE_ROWS)mask|=BIT(7);
        if(g->first+GUI_FILE_ROWS<total)mask|=BIT(8);
        for(unsigned i=0;i<GUI_FILE_ROWS;i++)if(g->first+i<total&&DirectoryName(g->first+i,s,false)[0])mask|=BIT(9+i);
        if(g->choice==CMD_EXEC_CUSTOM&&FileValid(g,s))mask|=BIT(13);
        return mask; /* No separate USE_FILE or fixed builtin shortcuts. */
    }
    if (g->page == GUI_OPERATIONS)
    {
        if (!g->offline_startup_dismissed) mask |= BIT(2) | BIT(3); /* Opening the confirmation is safe even while dependencies are missing. */
    }
    else
    {
        if (s->mounted) mask |= BIT(6);
        if (g->first >= GUI_FILE_ROWS) mask |= BIT(7);
        if (s->count <= MAX_CUSTOM_TRACKS && g->first + GUI_FILE_ROWS < s->count) mask |= BIT(8);
        for (unsigned i = 0; i < GUI_FILE_ROWS && g->first + i < s->count && s->count <= MAX_CUSTOM_TRACKS; ++i)
            if (s->mounted && Storage_IsSafeName(s->names[g->first + i])) mask |= BIT(9 + i);
        if (FileValid(g, s)) mask |= BIT(12) | BIT(13);
    }
    return mask;
}
void HmiGui_Sync(HmiGui *g, LocalUi *u, const AppSnapshot *a, const StorageSnapshot *s)
{
    if (!g || !u || !a || !s)
        return;
    u->device.path_configured = a->path_configured;
    u->device.path_active = a->path_active;
    u->device.path_session = a->path_session;
    u->device.path_result = a->path_result;
    u->device.path_load_result = a->path_load_result;
    u->device.path_stop_confirmed = a->path_stop_confirmed;
    if (g->developer.active && !DeveloperIdle(g,u,a)) {
        HmiDeveloper_Invalidate(&g->developer);
        g->page = GUI_OPERATIONS;
        ++g->revision;
    }
    if(g->page==HMI_SINGLE_PAGE && (a->robot!=ROBOT_DISABLED || Busy(a) || g->waiting || g->wait_ticket || u->pending_command || g->stop_pending)) {
        HmiSingle_Close();HmiCascade_Close();g->page=GUI_OPERATIONS;++g->revision;
    }
    if (a->robot != ROBOT_FAULT) g->fault_dismissed = false;
    if (!OfflineStartupFailure(u, a)) g->offline_startup_dismissed = false;
    if (g->waiting && !g->wait_ticket && a->command_revision != g->wait_revision)
    {
        g->waiting = false;
        g->last_result = a->command_result;
        u->pending_command = false; /* A real dispatch acknowledgement takes precedence over terminal state. */
    }
    else if (g->waiting && (a->robot == ROBOT_FAULT ||
             (g->wait_command != CMD_ACKNOWLEDGE && (a->robot == ROBOT_SOFT_STOPPED ||
               (a->operation.state == OP_ERROR && !(g->offline_startup_dismissed && StartupErrorOnly(u, a) &&
                (g->wait_command == CMD_SCAN_TRACKS || g->wait_command == CMD_DELETE_CUSTOM))) || a->operation.aborted))))
    {
        g->waiting = false;
        u->pending_command = false;
        g->last_result = a->operation.result != ARM_OK ? a->operation.result :
            (a->robot == ROBOT_FAULT ? ARM_FAULT : ARM_NOT_READY);
        ++g->revision; /* Revocation is not a fabricated business command acknowledgement. */
    }
    if (a->robot == ROBOT_FAULT || (a->path_session && !a->path_active)) g->stop_pending = false;
    if (g->stop_pending && (a->operation.aborted || a->operation.state == OP_SOFT_STOPPING ||
                           a->robot == ROBOT_SOFT_STOPPED))
        g->stop_pending = false;
    if (g->catalog_revision != s->revision)
    {
        g->catalog_revision = s->revision;
        g->first = 0;
        g->selected = GUI_NO_FILE;
        g->custom[0] = 0;
        if (g->choice == CMD_EXEC_CUSTOM) g->choice = CMD_GO_HOME;
        if (g->dialog == GUI_DELETE_CONFIRM || u->start_command == CMD_EXEC_CUSTOM)
            g->dialog = GUI_NORMAL;
        ++g->revision;
    }
    if(Unified(g)&&g->first>=DirectoryCount(s)) {
        g->first=((DirectoryCount(s)-1U)/GUI_FILE_ROWS)*GUI_FILE_ROWS;
        ++g->revision;
    }
    /* A confirmation always names the exact command copied into LocalUi, even if a
     * faulty producer changes catalogue bytes without advancing its revision. */
    bool changed_delete = g->dialog == GUI_DELETE_CONFIRM &&
        (!FileValid(g,s) || strcmp(u->custom_name,s->names[g->selected]));
    bool changed_start = g->dialog == GUI_START_CONFIRM &&
        (u->start_command != g->choice || (g->choice == CMD_EXEC_CUSTOM &&
         (!CustomValid(g,s) || strcmp(u->custom_name,g->custom))));
    if (changed_delete || changed_start)
    {
        g->dialog=GUI_NORMAL;u->page=UI_PAGE_ACTIONS;u->navigation_depth=0;++g->revision;
    }
    AppCommand ignored;
    (void)LocalUi_Handle(u, UI_EVENT_NONE, a->startup, a->robot, &a->operation, s, &ignored);
    if (Busy(a) || ResultBlocks(g, u, a) || g->waiting || u->show_error)
        g->dialog = GUI_NORMAL;
    uint32_t controls = Controls(g, u, a, s);
    if (controls != g->controls)
    {
        g->controls = controls;
        ++g->revision;
    }
}
static unsigned ActionBit(uint16_t action)
{
    switch (action)
    {
    case HMI_GUI_OPERATIONS: return 0;
    case HMI_GUI_FILES: return 1;
    case HMI_GUI_HOME: case HMI_GUI_SMALL: case HMI_GUI_MEDIUM: case HMI_GUI_LARGE: return 2;
    case HMI_GUI_START: return 3;
    case HMI_GUI_START_YES: return 4;
    case HMI_GUI_BACK: return 5;
    case HMI_GUI_REFRESH: return 6;
    case HMI_GUI_FILE_PREV: return 7;
    case HMI_GUI_FILE_NEXT: return 8;
    case HMI_GUI_FILE_0: case HMI_GUI_FILE_1: case HMI_GUI_FILE_2: return 9 + action - HMI_GUI_FILE_0;
    case HMI_GUI_USE_FILE: return 12;
    case HMI_GUI_DELETE: return 13;
    case HMI_GUI_DELETE_YES: return 14;
    case HMI_KEY_RECORD_FINISH: return 15;
    case HMI_KEY_BACK: return 16;
    case HMI_SINGLE_ENTER: return 27;
    case HMI_SINGLE_STOP: return 28;
    case HMI_DEV_ENTER: return 17;
    case HMI_DEV_EXIT: return 18;
    case HMI_DEV_AXIS_PREV: return 19;
    case HMI_DEV_AXIS_NEXT: return 20;
    case HMI_DEV_KP_DOWN: return 21;
    case HMI_DEV_KP_UP: return 22;
    case HMI_DEV_KD_DOWN: return 23;
    case HMI_DEV_KD_UP: return 24;
    case HMI_DEV_APPLY_RAM: return 25;
    case HMI_DEV_DISCARD: return 26;
    default: return 31;
    }
}
bool HmiGui_Handle(HmiGui *g, LocalUi *u, uint16_t action, const AppSnapshot *a,
                    const StorageSnapshot *s, AppCommand *cmd)
{
    if (!g || !u || !a || !s || !cmd)
        return false;
    g->last_action_accepted = false;
    *cmd = (AppCommand){.source = CONTROL_SOURCE_LOCAL};
    HmiGui_Sync(g, u, a, s);
    if (action == HMI_GUI_HELLO)
    {
        g->last_action_accepted = true;
        HmiGui_ResetLink(g, u);
        return false;
    }
    if (action == HMI_KEY_SOFT_STOP)
    {
        g->last_action_accepted = true;
        g->dialog = GUI_NORMAL;
        g->waiting = false;
        g->stop_pending = true;
        HmiDeveloper_Invalidate(&g->developer);
        HmiSingle_Close();HmiCascade_Close();
        u->pending_command = false;
        cmd->type = CMD_SOFT_STOP;
        ++g->revision;
        return true;
    }
    unsigned bit = ActionBit(action);
    if (!(g->controls & BIT(bit)))
        return false;
    g->last_action_accepted = true;
    ++g->revision;
    bool submit = false;
    if(g->local_navigation && (g->page==10U || g->page==11U)) {
        if(action==HMI_DEV_EXIT){HmiCascade_Close();g->page=GUI_DEVELOPER;g->local_logical=7U;}
        else {ArmResult r=HmiCascade_Handle(action,g->page==10U,g->single_session,g->single_permit,u->device.now_ms,PidPageIdle(g,u,a));g->last_action_accepted=r==ARM_OK;}
        return false;
    }
    if(action==HMI_SINGLE_ENTER || g->page==HMI_SINGLE_PAGE) {
        if(!g->developer_secure_channel) {g->last_action_accepted=false;return false;}
        if(action==HMI_SINGLE_ENTER) {HmiDeveloper_Invalidate(&g->developer);g->page=(HmiGuiPage)HMI_SINGLE_PAGE;HmiSingle_Open(g->developer.axis,g->single_session,u->device.now_ms);}
        else if(action==HMI_DEV_EXIT) {HmiSingle_Close();HmiCascade_Close();g->page=GUI_OPERATIONS;}
        else if(action==HMI_DEV_AXIS_PREV || action==HMI_DEV_AXIS_NEXT) {g->developer.axis=(uint16_t)((g->developer.axis+(action==HMI_DEV_AXIS_NEXT?1U:AXIS_COUNT-1U))%AXIS_COUNT);HmiSingle_Open(g->developer.axis,g->single_session,u->device.now_ms);}
        else if(action==HMI_DEV_APPLY_RAM) {g->last_action_accepted=HmiSingle_Arm(g->single_permit,u->device.now_ms)==ARM_OK;}
        else if(action==HMI_DEV_DISCARD || action==HMI_SINGLE_STOP) {HmiSingle_Close();HmiCascade_Close();HmiSingle_Open(g->developer.axis,g->single_session,u->device.now_ms);}
        else g->last_action_accepted=false;
        if(g->local_navigation)g->local_logical=(uint16_t)g->page;
        return false;
    }
    if (HmiDeveloper_IsAction(action)) {
        if (!g->developer_secure_channel) { g->last_action_accepted = false; return false; }
        ArmResult r = HmiDeveloper_Handle(&g->developer, action,
            a->robot == ROBOT_DISABLED && !u->device.output_armed, DeveloperIdle(g,u,a));
        g->last_action_accepted = r == ARM_OK;
        if (r == ARM_OK) g->page = g->developer.active ? GUI_DEVELOPER : GUI_OPERATIONS;
        if(g->local_navigation)g->local_logical=(uint16_t)g->page;
        return false; /* RAM-only navigation/configuration, never an AppCommand. */
    }
    if (action == HMI_GUI_OPERATIONS || action == HMI_GUI_FILES)
    {
        HmiDeveloper_Invalidate(&g->developer);
        g->page = action == HMI_GUI_FILES ? GUI_FILES : GUI_OPERATIONS;
    }
    else if (action >= HMI_GUI_HOME && action <= HMI_GUI_LARGE)
    {
        g->choice = (AppCommandType)(CMD_GO_HOME + action - HMI_GUI_HOME);
        g->custom[0] = 0;
    }
    else if (action == HMI_GUI_START)
    {
        u->page = UI_PAGE_START_CONFIRM;
        u->selected = 1;
        u->start_command = g->choice;
        u->catalog_revision = s->revision;
        u->navigation_depth = 0;
        (void)Text_Format(u->custom_name, sizeof(u->custom_name), "%s", g->custom);
        g->dialog = GUI_START_CONFIRM;
    }
    else if (action == HMI_GUI_DELETE)
    {
        u->page = UI_PAGE_DELETE_CONFIRM;
        u->selected = 1;
        u->catalog_revision = s->revision;
        u->navigation_depth = 0;
        (void)Text_Format(u->custom_name, sizeof(u->custom_name), "%s", s->names[g->selected]);
        g->dialog = GUI_DELETE_CONFIRM;
    }
    else if (action == HMI_GUI_START_YES || action == HMI_GUI_DELETE_YES)
    {
        u->selected = 0;
        submit = LocalUi_Handle(u, FORWARD, a->startup, a->robot, &a->operation, s, cmd);
        g->dialog = GUI_NORMAL;
    }
    else if (action == HMI_GUI_BACK)
    {
        if (g->dialog != GUI_NORMAL)
        {
            g->dialog = GUI_NORMAL;
            (void)LocalUi_Handle(u, BACK, a->startup, a->robot, &a->operation, s, cmd);
        }
        else if (StartupErrorOnly(u, a))
        {
            g->offline_startup_dismissed = true;
            g->page = GUI_FILES;
            u->show_error = false;
            u->pending_command = false;
            g->last_result = ARM_OK; /* Dismiss advisory locally; never ACK/reset a failed startup. */
        }
        else if (a->robot == ROBOT_FAULT)
        {
            g->fault_dismissed = true;
            g->page = GUI_FILES;
            u->show_error = false;
            g->last_result = ARM_OK; /* Local viewing only; never submit ACK/reset/motion for a fault. */
        }
        else
        {
            submit = LocalUi_Handle(u, BACK, a->startup, a->robot, &a->operation, s, cmd);
            g->last_result = ARM_OK;
        }
    }
    else if (action == HMI_GUI_REFRESH)
    {
        u->page = UI_PAGE_TF;
        u->selected = 2;
        submit = LocalUi_Handle(u, FORWARD, a->startup, a->robot, &a->operation, s, cmd);
    }
    else if (action == HMI_GUI_FILE_PREV || action == HMI_GUI_FILE_NEXT)
        g->first = action == HMI_GUI_FILE_PREV ? g->first - GUI_FILE_ROWS : g->first + GUI_FILE_ROWS;
    else if (action >= HMI_GUI_FILE_0 && action <= HMI_GUI_FILE_2) {
        unsigned index=g->first+action-HMI_GUI_FILE_0;
        if(Unified(g)) {
            if(index<4){g->choice=(AppCommandType)(CMD_GO_HOME+index);g->selected=GUI_NO_FILE;g->custom[0]=0;}
            else {g->selected=index-4;g->choice=CMD_EXEC_CUSTOM;(void)Text_Format(g->custom,sizeof(g->custom),"%s",s->names[g->selected]);}
        } else g->selected=index;
    }
    else if (action == HMI_GUI_USE_FILE)
    {
        g->choice = CMD_EXEC_CUSTOM;
        (void)Text_Format(g->custom, sizeof(g->custom), "%s", s->names[g->selected]);
        g->page = GUI_OPERATIONS;
    }
    else if (action == HMI_KEY_RECORD_FINISH || action == HMI_KEY_BACK)
        submit = LocalUi_Handle(u, action == HMI_KEY_RECORD_FINISH ? FORWARD : BACK,
                                a->startup, a->robot, &a->operation, s, cmd);
    if (submit)
    {
        g->waiting = true;
        g->wait_revision = a->command_revision;
        g->wait_command = cmd->type;
        memcpy(g->wait_name, cmd->name, sizeof(g->wait_name));
    }
    if(g->local_navigation) {
        HmiGuiMode m=HmiGui_Mode(g,u,a);
        g->local_logical=m==GUI_NORMAL?(uint16_t)g->page:(uint16_t)(m+1U);
    }
    return submit;
}
void HmiGui_Acknowledge(HmiGui *g, LocalUi *u, uint32_t ticket, ArmResult result)
{
    if (!g || !u || !ticket || ticket != g->wait_ticket) return;
    g->wait_ticket = 0;
    g->waiting = false;
    u->pending_command = false;
    g->last_result = result;
    LocalUi_SetCommandResult(u, result);
    ++g->revision;
}
void HmiGui_SecureSync(HmiGui *g, HmiDgus *h, const LocalUi *u, const AppSnapshot *a, const StorageSnapshot *s)
{
    if (!g || !h || !u || !a || !s) return;
    if(g->navigation_resync) {h->secure.observed_page_valid=false;g->navigation_resync=false;}
    if(g->local_navigation)h->secure.requested_picture=(uint16_t)(g->local_logical<10U?g->variant*10U+g->local_logical:40U+g->variant*2U+g->local_logical-10U);
    memcpy(g->single_session,h->secure.session,sizeof(g->single_session));g->single_permit=h->secure.permit;
    g->developer_secure_channel = h->secure.enabled;
    if (!h->secure.enabled) { HmiDeveloper_Invalidate(&g->developer); return; }
    /* Explicit, zero-initialized immutable context, compared byte-for-byte (no hash collision).
     * Include target names themselves: a buggy catalogue producer cannot reuse a revision. */
    struct { uint32_t fields[63]; uint32_t single[6]; uint32_t cascade[24]; char names[8][STORAGE_NAME_BYTES]; } c = {0};
    const uint32_t fields[] = {
        g->variant,g->local_logical,g->page,g->dialog,g->choice,g->first,g->selected,g->controls,g->waiting,g->wait_ticket,
        g->stop_pending,g->last_result,g->fault_dismissed,g->offline_startup_dismissed,
        u->page,u->selected,u->error,u->start_command,u->show_error,u->pending_command,
        (uint32_t)a->path_configured | ((uint32_t)a->path_active<<1) | ((uint32_t)a->path_session<<2) | ((uint32_t)a->path_stop_confirmed<<3) | ((uint32_t)a->path_result<<8) | ((uint32_t)a->path_load_result<<16),
        a->startup,a->robot,a->operation.state,a->operation.aborted,a->command_revision,
        a->operation.file_kind,a->operation.file_state,a->operation.file_result,a->operation.storage_only,
        s->revision,s->count,s->mounted,s->last_error,s->factory_available[0],s->factory_available[1],s->factory_available[2],
        u->device.output_armed,u->device.motors_configured,u->device.can_ready,u->device.online_motors,
        u->device.force_valid,u->device.force_calibrated,u->device.force_online,s->list_full,
        a->operation.result,a->operation.track_result,(uint32_t)a->operation.factory_index,a->command_result,
        g->developer.active,g->developer.axis,g->developer.kp,g->developer.kd_tenths,
        g->developer.dirty,g->developer.revision,g->developer.last_result,g->developer_secure_channel,
        g->developer.ram[0].kp | ((uint32_t)g->developer.ram[0].kd_tenths<<16) | ((uint32_t)g->developer.ram[0].valid<<31),
        g->developer.ram[1].kp | ((uint32_t)g->developer.ram[1].kd_tenths<<16) | ((uint32_t)g->developer.ram[1].valid<<31),
        g->developer.ram[2].kp | ((uint32_t)g->developer.ram[2].kd_tenths<<16) | ((uint32_t)g->developer.ram[2].valid<<31),
        g->developer.ram[3].kp | ((uint32_t)g->developer.ram[3].kd_tenths<<16) | ((uint32_t)g->developer.ram[3].valid<<31),
        g->developer.ram[4].kp | ((uint32_t)g->developer.ram[4].kd_tenths<<16) | ((uint32_t)g->developer.ram[4].valid<<31),
        g->developer.ram[5].kp | ((uint32_t)g->developer.ram[5].kd_tenths<<16) | ((uint32_t)g->developer.ram[5].valid<<31)};
    _Static_assert(ARM_FINISHED<256 && TRACK_LIST_FULL<256,"Packed path result exceeds byte");
    _Static_assert(sizeof(c)<=HMI_SECURE_CONTEXT_BYTES,"GUI immutable context buffer too small");
    memcpy(c.fields,fields,sizeof(fields));
    SingleAxis sa;HmiSingle_Get(&sa);
    c.single[0]=sa.axis;c.single[1]=sa.io.permitted;c.single[2]=sa.config[sa.axis].revision;
    c.single[3]=sa.config[sa.axis].proofs | (sa.reference_confirmed[sa.axis]?0x80000000UL:0U);c.single[4]=sa.open;c.single[5]=SingleAxis_ValidConfig(&sa.config[sa.axis]);
    HmiCascade_Bind(c.cascade);
    for (unsigned i=0;i<GUI_FILE_ROWS;i++) {
        unsigned index=g->first+i;
        if(Unified(g)){if(index<4)continue;index-=4;}
        if(s->count<=MAX_CUSTOM_TRACKS&&index<s->count)memcpy(c.names[i],s->names[index],STORAGE_NAME_BYTES);
    }
    memcpy(c.names[3],g->custom,STORAGE_NAME_BYTES);
    memcpy(c.names[4],u->custom_name,STORAGE_NAME_BYTES);
    if (s->count<=MAX_CUSTOM_TRACKS && g->selected<s->count) memcpy(c.names[5],s->names[g->selected],STORAGE_NAME_BYTES);
    memcpy(c.names[6],a->operation.name,STORAGE_NAME_BYTES);
    memcpy(c.names[7],g->wait_name,STORAGE_NAME_BYTES);
    uint32_t allowed=0;
    const uint16_t actions[] = {HMI_KEY_BACK,HMI_KEY_RECORD_FINISH,HMI_GUI_OPERATIONS,HMI_GUI_FILES,
        HMI_GUI_HOME,HMI_GUI_SMALL,HMI_GUI_MEDIUM,HMI_GUI_LARGE,HMI_GUI_START,HMI_GUI_START_YES,HMI_GUI_BACK,
        HMI_GUI_REFRESH,HMI_GUI_FILE_PREV,HMI_GUI_FILE_NEXT,HMI_GUI_FILE_0,HMI_GUI_FILE_1,HMI_GUI_FILE_2,
        HMI_GUI_USE_FILE,HMI_GUI_DELETE,HMI_GUI_DELETE_YES,
        HMI_DEV_ENTER,HMI_DEV_EXIT,HMI_DEV_AXIS_PREV,HMI_DEV_AXIS_NEXT,HMI_DEV_KP_DOWN,HMI_DEV_KP_UP,
        HMI_DEV_KD_DOWN,HMI_DEV_KD_UP,HMI_DEV_APPLY_RAM,HMI_DEV_DISCARD,HMI_SINGLE_ENTER,HMI_SINGLE_STOP};
    for (unsigned i=0;i<sizeof(actions)/sizeof(actions[0]);i++)
        if (g->controls & BIT(ActionBit(actions[i]))) allowed |= BIT(i);
    HmiDgus_SecureBind(h,&c,sizeof(c),allowed);
}
void HmiGui_SubmitResult(HmiGui *g, LocalUi *u, ArmResult r)
{
    if (g && u && r != ARM_OK)
    {
        g->waiting = false;
        g->last_result = r;
        LocalUi_SetCommandResult(u, r);
        ++g->revision;
    }
}
static const char *PidStageName(const CurrentPidTrial*t,bool en)
{
 switch(t->mode){
 case CPT_IDLE:return en?"Not prepared":"未准备";
 case CPT_PREPARING:return en?"Preparing":"准备中";
 case CPT_READY:return t->reference_confirmed?(en?"Ready to enable":"待使能"):(en?"Confirm space":"待确认净空");
 case CPT_ENABLING:return en?"Enabling":"使能中";
 case CPT_VERIFYING:return en?"Checking":"校验参数中";
 case CPT_HOLDING:return en?"Ready to RUN":"可运行";
 case CPT_RUNNING:return en?"Running":"运行中";
 case CPT_STOPPING:return en?"Stopping":"停止中";
 case CPT_DONE:return en?"Stop confirmed":"已确认停止";
 default:return en?"Fault - inspect":"故障，请检查";
 }
}
static const char *PidResultName(ArmResult r,bool en)
{
 switch(r){
 case ARM_OK:return en?"OK":"正常";
 case ARM_INVALID_ARGUMENT:return en?"Invalid value":"参数无效";
 case ARM_OUT_OF_LIMIT:return en?"Range limit":"超过试验范围";
 case ARM_NOT_READY:return en?"Not ready":"条件未就绪";
 case ARM_OUTPUT_DISABLED:return en?"Output locked":"输出被锁定";
 case ARM_BUS_ERROR:return en?"CAN error":"CAN通信异常";
 case ARM_TIMEOUT:return en?"Timed out":"已超时";
 case ARM_FAULT:return en?"Inspect motor":"请检查电机故障";
 case ARM_NOT_CONFIGURED:return en?"Set PID/cfg":"请配置电机及PID";
 default:return en?"Request rejected":"请求被拒绝";
 }
}
static const char *ArmMessage(ArmResult result)
{
    switch (result)
    {
    case ARM_INVALID_ARGUMENT: return "操作请求无效，请重新选择";
    case ARM_OUT_OF_LIMIT: return "动作超出限位，已拒绝执行";
    case ARM_NOT_READY: return "设备尚未就绪，请检查状态";
    case ARM_OUTPUT_DISABLED: return "电机输出未使能";
    case ARM_QUEUE_FULL: return "请求队列已满，请稍后重试";
    case ARM_BUS_ERROR: return "通信异常，请检查连接";
    case ARM_TIMEOUT: return "等待超时，请检查设备";
    case ARM_FAULT: return "设备存在故障，请先排除";
    case ARM_NOT_CONFIGURED: return "设备尚未配置";
    default: return "操作未完成，请检查设备状态";
    }
}
static const char *TrackMessage(TrackResult result)
{
    switch (result)
    {
    case TRACK_BAD_FORMAT: case TRACK_UNSUPPORTED_VERSION: return "轨迹格式无效，请检查文件";
    case TRACK_BAD_CRC: return "轨迹校验失败，请更换文件";
    case TRACK_WRONG_MODEL: return "轨迹与机械臂型号不匹配";
    case TRACK_BUFFER_FULL: return "录制点数已满，请结束录制";
    case TRACK_LIMIT_ERROR: return "轨迹超出限位，已拒绝执行";
    case TRACK_IO_ERROR: return "存储读写失败，请检查存储卡";
    case TRACK_INVALID_NAME: return "文件名无效，请重新选择";
    case TRACK_LIST_FULL: return "目录已满，请清理个人轨迹";
    case TRACK_ABORTED: return "操作已取消，不会自动继续";
    default: return "存储卡或轨迹尚未就绪";
    }
}
static const char *FileTitle(OperationFileKind kind)
{
    return kind == OP_FILE_REFRESH ? "刷新文件列表" : kind == OP_FILE_DELETE ? "删除个人轨迹" : "保存轨迹";
}
static const char *CurrentName(const HmiGui *g, const AppSnapshot *a, const char *chosen)
{
    const OperationSnapshot *o = &a->operation;
    if (g->waiting && FileCommand(g->wait_command))
        return g->wait_command == CMD_SCAN_TRACKS ? "刷新文件列表" :
            (g->wait_command == CMD_DELETE_CUSTOM && g->wait_name[0] ? g->wait_name : "保存轨迹");
    if (o->file_kind != OP_FILE_NONE)
        return o->name[0] ? o->name : FileTitle(o->file_kind);
    if (o->storage_only)
        return g->wait_command == CMD_SCAN_TRACKS ? "刷新文件列表" : "文件操作";
    if (g->stop_pending || o->aborted || a->robot == ROBOT_SOFT_STOPPED) return "软件停止";
    if (o->state == OP_RECORDING || o->state == OP_RECORD_PREPARE) return "录制轨迹";
    if (o->state == OP_SAVING) return "保存轨迹";
    if (Busy(a) || Terminal(a))
    {
        const char *products[] = {"小蛋糕", "中蛋糕", "大蛋糕"};
        if (o->factory_index >= 0 && o->factory_index < 3) return products[o->factory_index];
        if (o->name[0]) return o->name;
        if (a->startup == STARTUP_FAILED) return "启动失败";
        return "回待机";
    }
    return chosen;
}
static const char *RequestReason(ArmResult result)
{
    switch (result)
    {
    case ARM_INVALID_ARGUMENT: return "参数无效";
    case ARM_OUT_OF_LIMIT: return "超出限位";
    case ARM_NOT_READY: return "设备未就绪";
    case ARM_OUTPUT_DISABLED: return "输出未使能";
    case ARM_QUEUE_FULL: return "队列已满";
    case ARM_BUS_ERROR: return "通信故障";
    case ARM_TIMEOUT: return "等待超时";
    case ARM_FAULT: return "设备故障";
    case ARM_NOT_CONFIGURED: return "尚未配置";
    default: return "请检查状态";
    }
}
static void FileMessage(HmiGui *g, const AppSnapshot *a)
{
    const OperationSnapshot *o = &a->operation;
    const char *outcome;
    if (o->file_state == OP_FILE_PENDING)
        outcome = o->file_kind == OP_FILE_REFRESH ? "正在刷新文件列表" :
            (o->file_kind == OP_FILE_DELETE ? "正在删除所示文件" : "正在保存轨迹");
    else if (o->file_state == OP_FILE_ERROR) outcome = "文件操作失败，请检查结果";
    else if (o->file_kind == OP_FILE_REFRESH)
        outcome = o->file_result == TRACK_LIST_FULL ? "列表已刷新，部分文件未列出" : "文件列表已刷新";
    else outcome = o->file_kind == OP_FILE_DELETE ? "文件已删除" : "轨迹已保存";
    if (g->last_result != ARM_OK)
    {
        /* Latest request failure is primary; retain the independently completed I/O.
         * At most 21 BMP characters / 63 UTF-8 bytes, including the longest list result. */
        const char *file = o->file_state == OP_FILE_PENDING ? "文件处理中" :
            (o->file_state == OP_FILE_ERROR ? "文件操作失败" :
             (o->file_kind == OP_FILE_REFRESH ?
               (o->file_result == TRACK_LIST_FULL ? "列表已刷新，有省略" : "文件列表已刷新") :
               (o->file_kind == OP_FILE_DELETE ? "文件已删除" : "轨迹已保存")));
        (void)Text_Format(g->text[1], 64, "%s：%s；%s",
            g->wait_command == CMD_ACKNOWLEDGE ? "返回未受理" : "请求未受理",
            RequestReason(g->last_result), file);
        return;
    }
    const char *prefix = a->robot == ROBOT_FAULT ? "设备故障，" :
        (a->robot == ROBOT_SOFT_STOPPED ? "动作已停止，" :
         ((g->stop_pending || o->aborted) ? "软件停止已请求，" : ""));
    (void)Text_Format(g->text[1], 64, "%s%s", prefix, outcome);
}
static void Model(HmiGui *g, const LocalUi *u, const AppSnapshot *a, const StorageSnapshot *s)
{
    const char *choice[] = {"回待机", "小蛋糕", "中蛋糕", "大蛋糕"};
    const char *chosen = g->choice <= CMD_EXEC_FACTORY_LARGE ? choice[g->choice] : g->custom;
    (void)Text_Format(g->text[0], 64, "%s", CurrentName(g, a, chosen));
    g->text[12][0] = 0;
    if (g->choice == CMD_EXEC_CUSTOM && strlen(g->custom) > 16U)
    {
        memcpy(g->text[11], g->custom, 16U);
        g->text[11][16] = 0;
        (void)Text_Format(g->text[12], 64, "%s", g->custom + 16U);
    }
    else
        (void)Text_Format(g->text[11], 64, "%s", chosen);
    const char *message = "选择动作后，确认开始执行";
    HmiGuiMode mode = HmiGui_Mode(g, u, a);
    if (a->robot == ROBOT_FAULT) message = ArmMessage(ARM_FAULT);
    else if (a->operation.state == OP_ERROR && a->operation.track_result != TRACK_OK)
        message = TrackMessage(a->operation.track_result);
    else if (g->last_result != ARM_OK) message = ArmMessage(g->last_result);
    else if (u->show_error) message = UiStrings_Get(u->error);
    else if (g->waiting || u->pending_command) message = "请求已提交，等待控制任务确认";
    else if (g->stop_pending || a->operation.state == OP_SOFT_STOPPING) message = "正在处理软件停止请求";
    else if (a->robot == ROBOT_SOFT_STOPPED || a->operation.aborted) message = "动作已停止，不会自动继续";
    else if (g->offline_startup_dismissed && StartupErrorOnly(u, a)) message = "启动失败，运动禁用，可维护文件";
    else if (a->operation.state == OP_ERROR) message = ArmMessage(a->operation.result);
    else if (a->operation.state == OP_DONE) message = "操作已完成，返回后可重新选择";
    else if (mode == GUI_RECORDING) message = "录制中，结束并保存或取消录制";
    else if (Busy(a)) message = a->operation.storage_only ? "正在处理文件，请稍候" : "正在执行，请留意设备状态";
    else if (g->dialog == GUI_DELETE_CONFIRM) message = "确认将删除所选个人轨迹文件";
    else if (!CanStart(g, u, a, s)) message = "启动条件未满足，请检查设备状态";
    (void)Text_Format(g->text[1], 64, "%s", message);
    if (!g->waiting && a->operation.file_kind != OP_FILE_NONE && a->operation.file_state != OP_FILE_INACTIVE)
        FileMessage(g, a); /* Accepted I/O outcome is independent of the motion-stop flag. */
    const char *control = a->startup == STARTUP_UI_ONLY ? (ARM_NO_MOTOR_BRINGUP ? "UI only; CAN disabled" : "Single-axis commissioning") : !u->device.can_ready ? "CAN通信异常" :
        (a->robot == ROBOT_FAULT ? "设备故障" :
         (a->robot == ROBOT_SOFT_STOPPED ? "软件停止" :
          (a->startup == STARTUP_READY ? "设备已就绪" : "设备未就绪")));
    (void)Text_Format(g->text[2], 64, "%s", control);
    (void)Text_Format(g->text[3], 64, u->device.motors_configured ? "在线电机 %u/6" : "电机未配置 %u/6", u->device.online_motors);
    (void)Text_Format(g->text[4], 64, "%s", !u->device.force_online ? "压力传感器离线" :
        (!u->device.force_calibrated ? "压力尚未校准" : (u->device.force_valid ? "压力数据有效" : "压力数据无效")));
    (void)Text_Format(g->text[5], 64, "%s", !s->mounted ? "未挂载存储卡" :
        (s->last_error != TRACK_OK ? "存储操作有错误" : "存储卡已就绪"));
    for (unsigned i = 0; i < GUI_FILE_ROWS; ++i)
        (void)Text_Format(g->text[6+i], 64, "%s", s->count <= MAX_CUSTOM_TRACKS && g->first+i < s->count ? s->names[g->first+i] : "");
    (void)Text_Format(g->text[9], 64, "%s", FileValid(g, s) ? s->names[g->selected] : "");
    (void)Text_Format(g->text[10], 64, "%s", u->device.output_armed ? "电机输出已使能" : "当前输出已锁定");
    if (g->page == GUI_DEVELOPER && g->developer.active) {
        const HmiDeveloper *d = &g->developer;
        const HmiDeveloperGains *saved = &d->ram[d->axis];
        (void)Text_Format(g->text[0],64,"Developer J%u / 6",(unsigned)d->axis+1U);
        (void)Text_Format(g->text[1],64,"RAM only; no motor output");
        (void)Text_Format(g->text[6],64,"Kp: %u",(unsigned)d->kp);
        (void)Text_Format(g->text[7],64,"Kd: %u.%u",(unsigned)d->kd_tenths/10U,(unsigned)d->kd_tenths%10U);
        (void)Text_Format(g->text[8],64,"RAM %s Kp:%u Kd:%u.%u",saved->valid?"set":"unset",
            (unsigned)saved->kp,(unsigned)saved->kd_tenths/10U,(unsigned)saved->kd_tenths%10U);
        (void)Text_Format(g->text[9],64,"%s result:%u",d->dirty?"Unsaved draft":"No pending edits",(unsigned)d->last_result);
        (void)Text_Format(g->text[11],64,"CyberGear Kp/Kd; no Ki");
        (void)Text_Format(g->text[12],64,"Volatile RAM; no motor readback");
    }
    if(g->page==HMI_SINGLE_PAGE) {
        SingleAxis sa;HmiSingle_Get(&sa);const SingleAxisConfig *cfg=&sa.config[sa.axis];
        (void)Text_Format(g->text[0],64,"Single CyberGear J%u",sa.axis+1U);
        (void)Text_Format(g->text[1],64,"mode:%u result:%u",(unsigned)sa.mode,(unsigned)sa.result);
        if(SingleAxis_ValidConfig(cfg) && sa.feedback[sa.axis].online) {
            float q=(float)cfg->sign*(sa.feedback[sa.axis].position_rad-cfg->zero_motor_rad)/cfg->motor_per_joint;
            (void)Text_Format(g->text[6],64,"Feedback 0.1deg:%d",(int)(q*572.957795f));
        } else (void)Text_Format(g->text[6],64,"Joint feedback unavailable");
        (void)Text_Format(g->text[7],64,"Target 0.1deg:%d",(int)(sa.active_target_rad*572.957795f));
        (void)Text_Format(g->text[8],64,"Limits 0.1deg:%d / %d",(int)(cfg->lower_rad*572.957795f),(int)(cfg->upper_rad*572.957795f));
        (void)Text_Format(g->text[9],64,"%s",!SingleAxis_ValidConfig(cfg)?"NOT commissioned: no motion":(sa.reference_confirmed[sa.axis]?"Reference confirmed this session":"Reference required this session"));
        (void)Text_Format(g->text[10],64,"Release is NOT stop; support load");
        (void)Text_Format(g->text[11],64,"10s max powered session");
        (void)Text_Format(g->text[12],64,"%s",sa.io.permitted?"Output build gate ON":"Output build gate OFF");
    }
    /* Localized live data, not decorative online/success claims. Filename bytes stay intact. */
    if(g->local_navigation && g->variant>=2U) {
        const char *state=a->robot==ROBOT_FAULT?"Fault: motion blocked":
            g->stop_pending?"Stopping; support the load":
            (g->waiting||u->pending_command)?"Preparing your request":
            a->operation.state==OP_RECORDING?"Recording: save or cancel":
            a->operation.state==OP_ERROR?"Operation failed; check status":
            a->operation.state==OP_DONE?"Operation completed":
            Busy(a)?"Operation in progress":
            g->dialog==GUI_DELETE_CONFIRM?"Confirm deletion of selected file":
            !CanStart(g,u,a,s)?"Device not ready to move":"Choose action, then confirm";
        if(g->page!=7U && g->page!=8U) {
            const char *names[]={"Home","Factory small","Factory medium","Factory large"};
            const char *name=g->choice<=CMD_EXEC_FACTORY_LARGE?names[g->choice]:g->custom;
            if(a->operation.name[0]&&(Busy(a)||Terminal(a)))name=a->operation.name;
            (void)Text_Format(g->text[0],64,"%s",name);
            (void)Text_Format(g->text[1],64,"%s",state);
            if(g->last_result!=ARM_OK)(void)Text_Format(g->text[1],64,"Request failed; check device");
            if(g->choice!=CMD_EXEC_CUSTOM)(void)Text_Format(g->text[11],64,"%s",name);
            (void)Text_Format(g->text[10],64,"%s",u->device.output_armed?"Motor output enabled":"Motor output disabled");
        }
        (void)Text_Format(g->text[2],64,"%s",a->startup==STARTUP_UI_ONLY?(ARM_NO_MOTOR_BRINGUP?"UI only; CAN disabled":"Single-axis commissioning"):!u->device.can_ready?"CAN not ready":a->startup==STARTUP_READY?"Startup ready":"Device not ready");
        (void)Text_Format(g->text[3],64,"%s %u/6",u->device.motors_configured?"Motors online":"Unconfigured motors",u->device.online_motors);
        (void)Text_Format(g->text[4],64,"%s",!u->device.force_online?"Force sensor offline":!u->device.force_calibrated?"Force calibration required":u->device.force_valid?"Force reading valid":"Force reading invalid");
        (void)Text_Format(g->text[5],64,"%s",!s->mounted?"TF card not mounted":s->last_error!=TRACK_OK?"TF card reports error":"TF card ready");
    }
    if(g->local_navigation && g->variant<2U && g->page==7U) {
        (void)Text_Format(g->text[0],64,"开发者 关节%u/6",(unsigned)g->developer.axis+1U);
        (void)Text_Format(g->text[1],64,"仅修改内存，不驱动电机");
        (void)Text_Format(g->text[9],64,"%s 结果:%u",g->developer.dirty?"尚未应用":"无待应用修改",(unsigned)g->developer.last_result);
        (void)Text_Format(g->text[10],64,"Kp/Kd不是完整PID，无Ki");
        const HmiDeveloperGains *saved=&g->developer.ram[g->developer.axis];
        (void)Text_Format(g->text[8],64,"%s Kp:%u Kd:%u.%u",saved->valid?"已应用":"未应用",saved->kp,saved->kd_tenths/10U,saved->kd_tenths%10U);
    }
    if(g->local_navigation && g->variant<2U && g->page==8U) {
        SingleAxis live;HmiSingle_Get(&live);
        (void)Text_Format(g->text[0],64,"单轴 关节%u/6",live.axis+1U);
        (void)Text_Format(g->text[1],64,"状态:%u 结果:%u",(unsigned)live.mode,(unsigned)live.result);
        const SingleAxisConfig *cfg=&live.config[live.axis];
        if(SingleAxis_ValidConfig(cfg) && live.feedback[live.axis].online) {
            float q=(float)cfg->sign*(live.feedback[live.axis].position_rad-cfg->zero_motor_rad)/cfg->motor_per_joint;
            (void)Text_Format(g->text[6],64,"实际(0.1度):%d",(int)(q*572.957795f));
        } else (void)Text_Format(g->text[6],64,"尚无有效关节反馈");
        (void)Text_Format(g->text[7],64,"目标(0.1度):%d",(int)(live.active_target_rad*572.957795f));
        (void)Text_Format(g->text[8],64,"限位(0.1度):%d/%d",(int)(cfg->lower_rad*572.957795f),(int)(cfg->upper_rad*572.957795f));
        (void)Text_Format(g->text[9],64,"%s",!SingleAxis_ValidConfig(cfg)?"未完成校准，禁止运动":live.reference_confirmed[live.axis]?"本次上电参考已确认":"需确认本次上电参考");
        (void)Text_Format(g->text[10],64,"松手不停机，停用前托住负载");
        (void)Text_Format(g->text[11],64,"通电最多10秒，到期重新使能");
        (void)Text_Format(g->text[12],64,"%s",live.io.permitted?"构建允许输出，仍需使能":"构建禁止电机输出");
    }
    if(g->local_navigation && (g->page==8U||g->page==10U||g->page==11U)) {
        static PidCliSnapshot ps;static CascadeTrial ct;HmiCascade_Snapshot(&ps);HmiCascade_Get(&ct);bool en=g->variant>=2U;
        const CurrentPidTrial *t=&ps.trial;const CurrentPidTrialConfig *cfg=&ps.config;
        if(ps.config_ready)(void)Text_Format(g->text[0],64,en?"Motor ID %u / Profile %u":"电机ID %u / 协议档 %u",cfg->motor_id,cfg->profile);
        else (void)Text_Format(g->text[0],64,en?"Configure motor via CLI first":"请先用串口配置单电机");
        (void)Text_Format(g->text[1],64,"%s / %s",PidStageName(t,en),PidResultName(ct.result?ct.result:t->result,en));
        if(g->page==10U) {
            const char *labels_en[]={"Pos Kp","Pos Ki","Pos Kd","Speed Kp","Speed Ki","Speed Kd"};
            const char *labels_zh[]={"位置Kp","位置Ki","位置Kd","速度Kp","速度Ki","速度Kd"};
            bool changed=false;
            for(unsigned i=0;i<6;i++) {const CascadePidGains *gain=&ct.gains[ct.axis][i/3U];float value=i%3U==0?gain->kp:i%3U==1?gain->ki:gain->kd;unsigned micro=(unsigned)lroundf(value*1000000.0f);changed|=micro!=ps.gains_u[i];unsigned milli=(micro+500)/1000;
                (void)Text_Format(g->text[6+i],64,"%s%s %u.%03u",i==ct.field?"> ":"",en?labels_en[i]:labels_zh[i],milli/1000U,milli%1000U);}
            (void)Text_Format(g->text[12],64,en?(changed?"Draft changed; apply while stopped":"Matches applied RAM gains"):(changed?"草稿已改，请停用后应用":"与已应用内存参数一致"));
        }else{
            (void)Text_Format(g->text[6],64,ct.velocity_mode?(en?"Speed 0.1deg/s %d":"速度(0.1度/秒) %d"):(en?"Step 0.1deg %d":"步进(0.1度) %d"),ct.target_tenths);
            (void)Text_Format(g->text[7],64,en?"Duration %u.%us":"持续 %u.%u秒",(unsigned)ct.duration_ms/1000U,(unsigned)(ct.duration_ms%1000U)/100U);
            (void)Text_Format(g->text[8],64,en?"mrad %d/%d; travel %d":"净空mrad %d/%d 位移帽%d",(int)lroundf(cfg->lower_delta*1000),(int)lroundf(cfg->upper_delta*1000),(int)lroundf(fminf(.1f,fminf(-cfg->lower_delta,cfg->upper_delta))*1000));
            (void)Text_Format(g->text[9],64,en?"IQ cap %umA; ref %u":"电流命令限幅%umA 参考%u",(unsigned)lroundf(cfg->current_a*1000),t->reference_confirmed);
            const char* owner=ps.owner==PID_OWNER_SCREEN?(en?"Screen":"触屏"):ps.owner==PID_OWNER_CLI?(en?"Serial":"串口"):(en?"None":"无");
            (void)Text_Format(g->text[10],64,"%s / %s",owner,PidStageName(t,en));
            (void)Text_Format(g->text[11],64,en?"Support motor; PREPARE unloads":"先支撑电机；准备操作会卸力");
            if(t->feedback.online&&(uint32_t)(u->device.now_ms-t->feedback.last_rx_tick)<=100U)(void)Text_Format(g->text[12],64,en?"Actual 0.1deg %d":"实际(0.1度) %d",(int)lroundf(t->feedback.position_rad*572.957795f));
            else (void)Text_Format(g->text[12],64,en?"No fresh motor feedback":"暂无新鲜电机反馈");
            if(g->page==8U) {
                memcpy(g->text[6],g->text[12],64);
                (void)Text_Format(g->text[7],64,en?"Target mrad %d; speed mode %u":"目标mrad %d 速度模式%u",(int)lroundf(t->target_position*1000),t->velocity_mode);
                (void)Text_Format(g->text[12],64,en?"Read only / owner %s":"只读状态 / 来源 %s",owner);
            }
        }
    }
    uint16_t flags = (s->mounted ? 1U : 0U) | (u->device.output_armed ? 2U : 0U) |
        (u->device.motors_configured ? 4U : 0U) | (u->device.can_ready ? 8U : 0U) |
        (u->device.force_valid ? 16U : 0U) | (s->list_full ? 32U : 0U) |
        (g->waiting ? 64U : 0U) | (u->show_error ? 128U : 0U);
    if(Unified(g)) {
        bool en=g->variant>=2U;
        const char*name=g->choice<=CMD_EXEC_FACTORY_LARGE?BuiltinName((unsigned)g->choice,en):g->custom;
        for(unsigned i=0;i<GUI_FILE_ROWS;i++)(void)Text_Format(g->text[6+i],64,"%s",DirectoryName(g->first+i,s,en));
        (void)Text_Format(g->text[9],64,"%s",name);
        if(!Busy(a)&&!g->waiting&&!u->pending_command&&g->dialog!=GUI_DELETE_CONFIRM&&a->robot!=ROBOT_FAULT&&!u->show_error&&g->last_result==ARM_OK&&a->operation.state!=OP_ERROR) {
            const char*reason=CanStart(g,u,a,s)?(en?"Selected; preview then confirm":"已选择，请查看后确认"):
                ((ARM_SINGLE_AXIS_MODE||ARM_NO_MOTOR_BRINGUP||a->startup!=STARTUP_READY||a->robot!=ROBOT_READY||!u->device.output_armed||!u->device.motors_configured||u->device.online_motors!=AXIS_COUNT)?
                (en?"Six-axis control not ready":"六轴控制未就绪"):(en?"Selected path prerequisites missing":"所选路径条件未满足"));
            (void)Text_Format(g->text[1],64,"%s",reason);
        }
    }
    unsigned listing_count=Unified(g)?DirectoryCount(s):s->count;
    const uint16_t status[GUI_STATUS_WORDS] = {
        0x0200, 0, (uint16_t)g->page, (uint16_t)mode, (uint16_t)g->controls, (uint16_t)(g->controls >> 16),
        (uint16_t)g->choice, (uint16_t)g->selected, (uint16_t)g->first, (uint16_t)listing_count,
        (uint16_t)(g->first/GUI_FILE_ROWS+1), (uint16_t)(listing_count ? (listing_count+GUI_FILE_ROWS-1)/GUI_FILE_ROWS : 1U),
        (uint16_t)a->operation.progress_percent, (uint16_t)a->operation.samples,
        (uint16_t)(a->operation.elapsed_ms/1000U), (uint16_t)a->startup, (uint16_t)a->robot,
        (uint16_t)a->operation.state, (uint16_t)a->command_result, (uint16_t)a->operation.result,
        (uint16_t)(a->operation.file_kind != OP_FILE_NONE ? a->operation.file_result : a->operation.track_result), (uint16_t)s->last_error, flags, (uint16_t)u->device.online_motors,
        (uint16_t)s->revision, (uint16_t)(s->revision >> 16), (uint16_t)a->command_revision,
        (uint16_t)(a->command_revision >> 16), (uint16_t)g->last_result, 0, 0, 0};
    memcpy(g->status, status, sizeof(status));
    if (a->startup == STARTUP_UI_ONLY && (a->path_configured || a->path_session) &&
        g->page != GUI_DEVELOPER && g->page != HMI_SINGLE_PAGE && g->page < 10U)
    {
        bool en = g->local_navigation && g->variant >= 2U;
        (void)Text_Format(g->text[2],64,"%s",en?"Custom path service":"自定义轨迹服务");
        if (a->path_active)
            (void)Text_Format(g->text[1],64,"%s",en?"Path processing; STOP available":"轨迹处理中，可随时停止");
        else if (a->path_session)
        {
            if (a->path_load_result != TRACK_OK)
                (void)Text_Format(g->text[1],64,en?"Path load failed: %u":"轨迹加载失败：%u",(unsigned)a->path_load_result);
            else if (a->path_result != ARM_OK)
                (void)Text_Format(g->text[1],64,en?"Path failed: %u; stop confirmed: %u":"轨迹失败：%u；停机确认：%u",(unsigned)a->path_result,(unsigned)a->path_stop_confirmed);
            else
                (void)Text_Format(g->text[1],64,"%s",a->path_stop_confirmed?(en?"Ended; motors disabled, support load":"轨迹结束，电机禁用，请承托负载"):(en?"Ended; stop NOT confirmed":"轨迹结束，尚未确认停机"));
        }
    }
}
bool HmiGui_Publish(HmiGui *g, HmiDgus *h, const LocalUi *u, const AppSnapshot *a,
                    const StorageSnapshot *s, uint32_t now, HmiWrite write, void *context)
{
    if (!g || !h || !u || !a || !s || !write)
        return false;
    if (g->publish_token != h->token ||
        (h->secure.enabled && g->publish_permit != h->secure.permit) ||
        (!h->secure.enabled && g->cursor > GUI_TEXT_FIELDS && (uint32_t)(now-g->publish_started_ms) >= 300U))
    {
        Model(g, u, a, s);
        g->publish_token = h->token;
        g->publish_permit = h->secure.permit;
        if (h->secure.enabled)
        {
            g->status[0] = HMI_SECURE_VERSION;
            const char *link_message = !h->secure.entropy_ok ? "屏幕权限未启用：随机源故障" :
                (h->secure.config_failed ? "屏幕通信配置校验失败" :
                 (!h->gui_connected ? "正在连接屏幕，请等待通信确认" : NULL));
            if (link_message) (void)Text_Format(g->text[1],64,"%s",g->variant>=2U?
                (h->secure.config_failed?"Display connection unavailable":"Connecting to controller"):link_message);
        }
        g->status[1] = h->token;
        g->status[29] = h->gui_connected ? 1U : 0U;
        g->status[30] = h->parser.crc ? 1U : 0U;
        g->status[31] = GUI_FILE_ROWS;
        g->publish_started_ms = now;
        g->cursor = 0;
    }
    if (g->cursor > GUI_TEXT_FIELDS)
    {
        if (!h->secure.enabled) return true;
        bool ready=HmiDgus_SecurePublish(h,(const char (*)[64])g->text,g->status,write,context);
        if (ready && (uint32_t)(now-g->publish_started_ms)>=300U)
        {
            if(g->page==HMI_SINGLE_PAGE || g->page>=10U) {
                Model(g,u,a,s);
                const unsigned rows[]={1,6,7,8,9,10,11,12};
                for(unsigned r=0;r<8;r++) {
                    uint8_t text_data[64],text_frame[DGUS_MAX_FRAME];HmiDgus_EncodeText(g->text[rows[r]],text_data);
                    size_t bytes=Dgus_Write(text_frame,sizeof(text_frame),h->parser.crc,(uint16_t)(GUI_SECURE_VP_TEXT+rows[r]*GUI_SECURE_TEXT_STRIDE),text_data,64);
                    if(bytes) (void)write(context,text_frame,bytes);
                }
            }
            /* Progress-only refresh cannot change any action target or confirmation context. */
            uint8_t data[6],frame[DGUS_MAX_FRAME];
            const uint16_t progress[]={(uint16_t)a->operation.progress_percent,(uint16_t)a->operation.samples,(uint16_t)(a->operation.elapsed_ms/1000U)};
            for(unsigned i=0;i<3;i++){data[2*i]=(uint8_t)(progress[i]>>8);data[2*i+1]=(uint8_t)progress[i];}
            size_t n=Dgus_Write(frame,sizeof(frame),h->parser.crc,GUI_SECURE_VP_STATUS+12U,data,sizeof(data));
            if(n && write(context,frame,n))g->publish_started_ms=now;
        }
        return ready;
    }
    uint8_t data[GUI_SECURE_BLOCK_WORDS*2U], frame[DGUS_MAX_FRAME];
    unsigned offset=h->secure.enabled?20U:0U;
    if(h->secure.enabled)
    {
        uint16_t marker[10];
        for(unsigned i=0;i<4;i++){marker[2*i]=(uint16_t)(h->secure.session[i]>>16);marker[2*i+1]=(uint16_t)h->secure.session[i];}
        marker[8]=(uint16_t)(h->secure.permit>>16);marker[9]=(uint16_t)h->secure.permit;
        for(unsigned i=0;i<10;i++){data[2*i]=(uint8_t)(marker[i]>>8);data[2*i+1]=(uint8_t)marker[i];}
    }
    uint16_t vp;
    if (g->cursor < GUI_TEXT_FIELDS)
    {
        HmiDgus_EncodeText(g->text[g->cursor], data+offset);
        vp = h->secure.enabled ? (uint16_t)(GUI_SECURE_VP_TEXT-10U+g->cursor*GUI_SECURE_TEXT_STRIDE) :
            (uint16_t)(GUI_VP_TEXT+g->cursor*HMI_TEXT_WORDS);
    }
    else
    {
        for (unsigned i = 0; i < GUI_STATUS_WORDS; ++i)
        {
            data[offset+2*i] = (uint8_t)(g->status[i] >> 8);
            data[offset+2*i+1] = (uint8_t)g->status[i];
        }
        vp = h->secure.enabled ? GUI_SECURE_VP_STATUS-10U : GUI_VP_STATUS;
    }
    size_t n = Dgus_Write(frame, sizeof(frame), h->parser.crc, vp, data, offset+HMI_TEXT_WORDS*2U);
    if (!n || !write(context, frame, n))
    {
        ++h->tx_failures;
        return false; /* Resume this exact frame on the next poll; never restart at row zero. */
    }
    if (++g->cursor > GUI_TEXT_FIELDS && !h->secure.enabled)
        h->exposed = true; /* The status/token block commits the complete text snapshot last. */
    return true;
}
