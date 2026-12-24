package android.os;
public class UserManager{
public boolean isUserUnlocked(){return true;}
public boolean isUserUnlocked(UserHandle h){return true;}
public boolean isSystemUser(){return true;}
public boolean isUserRunning(UserHandle h){return true;}
public String getUserName(){return "";}
public int getUserCount(){return 1;}
}
